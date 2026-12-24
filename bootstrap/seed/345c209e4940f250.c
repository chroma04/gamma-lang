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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kkc9chc5kb2_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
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
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
typedef struct { gm_t88rcucg1b7uk a[4]; } gm_t3f48nlotlk49;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_t9qkh0rsooc8d a[56]; } gm_t5kdmrivid97p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta612fil812pm) == 24 && _Alignof(gm_ta612fil812pm) == 8 && offsetof(gm_ta612fil812pm, f0) == 0 && offsetof(gm_ta612fil812pm, f1) == 8 && offsetof(gm_ta612fil812pm, f2) == 16, "layout of `(is_and: bool, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_t88rcucg1b7uk f2; uint8_t pe[4]; } gm_tjbmaq4d1oucg;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk a[6]; } gm_tkfae4jn3ufjc;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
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
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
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
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
_Static_assert(sizeof(gm_tjbmaq4d1oucg) == 32 && _Alignof(gm_tjbmaq4d1oucg) == 8 && offsetof(gm_tjbmaq4d1oucg, f0) == 0 && offsetof(gm_tjbmaq4d1oucg, f1) == 8 && offsetof(gm_tjbmaq4d1oucg, f2) == 24, "layout of `SysSig`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkfae4jn3ufjc) == 24 && _Alignof(gm_tkfae4jn3ufjc) == 4 && offsetof(gm_tkfae4jn3ufjc, a) == 0, "layout of `[6]Ty`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t33n0l69h606q) == 40 && _Alignof(gm_t33n0l69h606q) == 8 && offsetof(gm_t33n0l69h606q, f0) == 0 && offsetof(gm_t33n0l69h606q, f1) == 32, "layout of `?SysSig`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_coerced_args_csd6vvs {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* vals */
    gm_t5si4verbkncp l7; /* e */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_copy_intrinsic_927eg0q {
    gm_frame h;
    gm_t5si4verbkncp l4; /* d */
    gm_t5si4verbkncp l5; /* s */
    gm_trqfvmjtt4sij l10; /* vals */
    void * ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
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
struct gm_fr_format_aoqs6rj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c6vg145 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_heap_intrinsic_rbu92n5 {
    gm_frame h;
    gm_trqfvmjtt4sij l12; /* l */
    gm_trqfvmjtt4sij l17; /* l */
    gm_trqfvmjtt4sij l22; /* l */
    void * ret;
};
struct gm_fr_int_ci6airg {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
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
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_nof7vfj {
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
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_optional_rh6okj3 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_t1h2m2d {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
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
struct gm_fr_sys_intrinsic_abk2fag {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* vals */
    gm_t5si4verbkncp l9; /* e */
    void * ret;
};
struct gm_fr_sys_sig_281pr5s {
    gm_frame h;
    gm_t5kdmrivid97p l3; /* <tmp> */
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
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_coerced_args_csd6vvs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_coerced_args_csd6vvs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_copy_intrinsic_927eg0q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_copy_intrinsic_927eg0q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aoqs6rj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aoqs6rj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c6vg145(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c6vg145_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_heap_intrinsic_rbu92n5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_heap_intrinsic_rbu92n5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_sys_effect_97o96a1(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_sys_effect_97o96a1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_sys_intrinsic_abk2fag(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_sys_intrinsic_abk2fag_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_sys_name_pcdoujk(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) void gm_f_sys_sig_281pr5s(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_sys_sig_281pr5s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_thread_entry_arg_ntrv19l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_thread_entry_arg_ntrv19l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys1_iubdpsh(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys1_iubdpsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_tys5_4sua51g(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_tys5_4sua51g_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
extern const gm_kkc9chc5kb2_t gm_kkc9chc5kb2[1] __attribute__((aligned(8)));
extern const uint8_t gm_s6h791v5191sh[11];
extern const uint8_t gm_sd0rfmo1vm5au[12];
extern const uint8_t gm_sjshc9nnj97ck[14];
extern const uint8_t gm_slbnluika7poc[11];
extern const uint8_t gm_sljdfefkkeqgn[90];
extern const uint8_t gm_smpdttgra9a1b[85];
extern const uint8_t gm_snhstdc4fol94[15];
extern const uint8_t gm_spica4gaklfma[27];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclbrqcr0vjbu7[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_sus2pjl36h2nd[10];
extern const uint8_t gm_svu77b52s0646[10];
extern const gm_tmpl gm_tpl1jgrbdjt2sm3;
extern const gm_tmpl gm_tpl4gs3p00joms4;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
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
    if (!t3) gm_trap("unwrap of null", gm_srcf5u59b6eh8ac, 97, 10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_b0_1 t7 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_b0_1 t6 = gm_f_error_89glhjr_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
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
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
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
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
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
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t4, &t7, t6);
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
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_aoqs6rj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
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
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1jgrbdjt2sm3), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c6vg145_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c6vg145 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spica4gaklfma));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_2kt92vg_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl4gs3p00joms4), t2);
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
    gm_tlehlk3mrhb8h t6;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_int_ci6airg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, uint16_t a2) {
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
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    GM_ST(gm_tjcj4j2gbh6c8, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
    gm_tlehlk3mrhb8h t4;
    gm_f_kind_jcnt4hm((void *)&t4, t2, GM_CONV(gm_csguankko4lmhd, t3));
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t6 = (uint8_t)((t5 == ((uint8_t)27ULL)));
    gm_tlehlk3mrhb8h t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)27ULL));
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
    gm_tlehlk3mrhb8h gm_l4;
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
            gm_l3 = t10;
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kkc9chc5kb2)));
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
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kkc9chc5kb2)));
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
    gm_tlehlk3mrhb8h t4;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_optional_rh6okj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
    gm_tlehlk3mrhb8h t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)13ULL));
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t4 + 8), t3);
    gm_t88rcucg1b7uk t5 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t4);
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
    gm_tlehlk3mrhb8h t6;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_ptr_t1h2m2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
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
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)8ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_61fb705_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_f_error_s6hn871_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
    gm_b16_8 t5 = gm_f_show_kmjeh8s_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_b16_8 t5 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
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
    gm_b0_1 t8 = gm_f_ty_vka2r8h_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
    gm_tlehlk3mrhb8h t6;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_slice_5dt9121_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_t88rcucg1b7uk a2) {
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
    gm_tlehlk3mrhb8h t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)10ULL));
    GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t6 + 8), t5);
    gm_t88rcucg1b7uk t7 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_string_ty_j74ff0o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_string_ty_j74ff0o F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_f_u8_ty_afkvj25_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t5 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)1), t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys1_iubdpsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_tys1_iubdpsh F;
    gm_t88rcucg1b7uk gm_l0; /* a */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_nof7vfj_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1) {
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
    gm_f_list_nof7vfj_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2) {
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
    gm_f_list_nof7vfj_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t2;
    void * t3 = (void *)((uint8_t *)&F.l3);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l3);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = (void *)((uint8_t *)&F.l3);
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b0_1 t11 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t9, t10);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_u8_ty_afkvj25_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_u8_ty_afkvj25 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t2, ((uint8_t)0), ((uint16_t)8ULL));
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
                                    gm_b0_1 t39 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t31, &(*(gm_tu9od693vb52r *)((uint8_t *)t38)));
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
                    gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 170, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l5;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t41;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t42);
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
inline __attribute__((aligned(4))) void gm_f_coerced_args_csd6vvs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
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
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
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
                                void * t30 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t23, t24, t29);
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
                                    void * t38 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t32, t33, t37);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t39 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t31, &(*(gm_tu9od693vb52r *)((uint8_t *)t38)));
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
                    gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 170, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t40 = gm_l5;
            uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t41;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t42);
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
    gm_tlehlk3mrhb8h gm_l11;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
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
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_srclbrqcr0vjbu7, 233, 43);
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
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t16, gm_srclbrqcr0vjbu7, 233, 77);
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
                        void * t25 = (void *)(((uint8_t *)t24) + 440);
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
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
                        gm_b0_1 t50 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t48, &(*(gm_tu9od693vb52r *)((uint8_t *)t49)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t51 = (void *)((uint8_t *)&F.l10);
                        void * t52 = gm_l9;
                        gm_b0_1 t53 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t51, &(*(gm_tu9od693vb52r *)((uint8_t *)t52)));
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
                        gm_t15hmfia7l7vj t57;
                        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)86ULL));
                        gm_tljc3t68rn7vt t58;
                        GM_ST(uint32_t, (uint8_t *)&t58 + 12, 0);
                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t58 + 0), t57);
                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t56);
                        gm_tl874t2atnlh3 t59 = gm_l2;
                        gm_t2utdmquh0c0o t60;
                        GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)34ULL));
                        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t60 + 8), t58);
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
    void * t67 = GM_LD(void *, (((uint8_t *)t66) + 384));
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
__attribute__((aligned(4))) void * gm_f_copy_intrinsic_927eg0q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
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
    gm_tlehlk3mrhb8h gm_l11;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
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
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t12, gm_srclbrqcr0vjbu7, 233, 43);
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
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t16, gm_srclbrqcr0vjbu7, 233, 77);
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
            void * t22 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t19, t20, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t22;
            {
                {
                    {
                        void * t23 = gm_l3;
                        void * t24 = gm_l0;
                        void * t25 = (void *)(((uint8_t *)t24) + 440);
                        void * t26 = gm_l0;
                        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
                        void * t28 = gm_l6;
                        gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
                        gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t25, t27, t29);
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
                    gm_t88rcucg1b7uk t38 = gm_f_slice_5dt9121_sso7d0d((void *)NULL, cx, NULL, t36, ((uint8_t)1), t37);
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
                    void * t44 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t40, t41, t43);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t88rcucg1b7uk t45 = gm_l8;
                    void * t46 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t39, t44, t45);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l9 = t46;
                    {
                        gm_trqfvmjtt4sij t47;
                        gm_f_list_vp1djv1_2_sso7d0d((void *)&t47, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t47;
                    }
                    {
                        void * t48 = (void *)((uint8_t *)&F.l10);
                        void * t49 = gm_l6;
                        gm_b0_1 t50 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t48, &(*(gm_tu9od693vb52r *)((uint8_t *)t49)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t51 = (void *)((uint8_t *)&F.l10);
                        void * t52 = gm_l9;
                        gm_b0_1 t53 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t51, &(*(gm_tu9od693vb52r *)((uint8_t *)t52)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t54 = gm_l3;
                        gm_t88rcucg1b7uk t55 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                        gm_t15hmfia7l7vj t57;
                        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)86ULL));
                        gm_tljc3t68rn7vt t58;
                        GM_ST(uint32_t, (uint8_t *)&t58 + 12, 0);
                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t58 + 0), t57);
                        GM_ST(gm_b16_8, ((uint8_t *)&t58 + 16), t56);
                        gm_tl874t2atnlh3 t59 = gm_l2;
                        gm_t2utdmquh0c0o t60;
                        GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t60 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t60 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t60 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)34ULL));
                        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t60 + 8), t58);
                        void * t61 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t55, &t60, t59);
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
    gm_b0_1 t65 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t62, t63, t64);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t66 = gm_l0;
    void * t67 = GM_LD(void *, (((uint8_t *)t66) + 384));
    gm_tl874t2atnlh3 t68 = gm_l2;
    void * t69 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t67, t68);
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
    gm_t15hmfia7l7vj gm_l8; /* op */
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
    gm_b16_8 gm_l23; /* vals */
    GM_STACK_CHECK(&F, 1780u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t15hmfia7l7vj gm_l24;
    gm_t15hmfia7l7vj gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    gm_t88rcucg1b7uk t29 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t29;
    {
        void * t30 = gm_l4;
        void * t31 = gm_l4;
        gm_t88rcucg1b7uk t32 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t31, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbngattl1fo51 t33;
        GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33 + 4), t32);
        gm_tlehlk3mrhb8h t34;
        memset(&t34, 0, sizeof t34);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)9ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t34 + 8), t33);
        gm_t88rcucg1b7uk t35 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t30, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t35;
    }
    gm_b16_8 t36 = gm_f_empty_slice_rcd2jln();
    gm_l7 = t36;
    gm_t15hmfia7l7vj t37;
    GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t37 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)79ULL));
    gm_l8 = t37;
    void * t38 = gm_l4;
    gm_t88rcucg1b7uk t39 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t39;
    {
        {
            {
                {
                    gm_b16_8 t40 = gm_l1;
                    gm_b16_8 t41;
                    GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sus2pjl36h2nd));
                    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(9));
                    uint8_t t42 = (gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
                    if (!t42) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t43 = gm_l1;
                    gm_b16_8 t44;
                    GM_ST(void *, (uint8_t *)&t44, (void *)(gm_sd0rfmo1vm5au));
                    GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(11));
                    uint8_t t45 = (gm_eq0iqiubfm7e(((uint8_t *)&t43), ((uint8_t *)&t44)));
                    if (!t45) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            {
                void * t46 = gm_l4;
                gm_tlehlk3mrhb8h t47;
                memset(&t47, 0, sizeof t47);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
                gm_t88rcucg1b7uk t48 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t46, &t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t48;
            }
            void * t49 = gm_l4;
            gm_t88rcucg1b7uk t50 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t49, ((uint8_t)0), ((uint16_t)32ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t50;
            {
                gm_trqfvmjtt4sij t51;
                gm_f_list_nof7vfj((void *)&t51, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t51;
            }
            {
                gm_t88rcucg1b7uk t52 = gm_l6;
                gm_t88rcucg1b7uk t53 = gm_l10;
                gm_t88rcucg1b7uk t54 = gm_l10;
                void * t55 = gm_l4;
                gm_t88rcucg1b7uk t56 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t57 = gm_l11;
                gm_t88rcucg1b7uk t58 = gm_l11;
                gm_tkfae4jn3ufjc t59;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 0), t52);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 4), t53);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 8), t54);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 12), t56);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 16), t57);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 20), t58);
                gm_l13 = t59;
            }
            void * t60 = (void *)((uint8_t *)&gm_l13);
            uint64_t t61 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t62;
            GM_ST(void *, (uint8_t *)&t62, (void *)(((uint8_t *)t60 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(t61));
            gm_l14 = t62;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t63 = gm_l15;
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t65 = (t63 < t64);
                    if (!t65) {
                        goto gm_lb6;
                    }
                    {
                        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t68 = gm_l15;
                        {
                            {
                                gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t66) + (uintptr_t)t68 * 4));
                                gm_l16 = t69;
                                void * t70 = (void *)((uint8_t *)&F.l12);
                                gm_t88rcucg1b7uk t71 = gm_l16;
                                gm_b0_1 t72 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t70, t71);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 195, 13);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t73 = gm_l15;
                    uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t74;
                }
            }
gm_lb6:;
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_l7 = t75;
            gm_b16_8 t76 = gm_l1;
            gm_b16_8 t77;
            GM_ST(void *, (uint8_t *)&t77, (void *)(gm_sus2pjl36h2nd));
            GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(9));
            uint8_t t78 = (gm_eq0iqiubfm7e(((uint8_t *)&t76), ((uint8_t *)&t77)));
            if (t78) {
                gm_t15hmfia7l7vj t79;
                GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t79 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t79 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t79 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)84ULL));
                gm_l24 = t79;
            } else {
                gm_t15hmfia7l7vj t80;
                GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)85ULL));
                gm_l24 = t80;
            }
            gm_t15hmfia7l7vj t81 = gm_l24;
            gm_l8 = t81;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t82 = gm_l1;
            gm_b16_8 t83;
            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_s6h791v5191sh));
            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(10));
            uint8_t t84 = (gm_eq0iqiubfm7e(((uint8_t *)&t82), ((uint8_t *)&t83)));
            if (!t84) {
                goto gm_lb11;
            }
            gm_t88rcucg1b7uk t85 = gm_l5;
            gm_t88rcucg1b7uk t86 = gm_l5;
            gm_b16_8 t87 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t87;
            gm_t15hmfia7l7vj t88;
            GM_ST(uint8_t, (uint8_t *)&t88 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t88 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t88 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)78ULL));
            gm_l8 = t88;
            void * t89 = gm_l4;
            gm_t88rcucg1b7uk t90 = gm_l6;
            gm_t88rcucg1b7uk t91 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t91;
            goto gm_lb1;
        }
gm_lb11:;
        {
            gm_b16_8 t92 = gm_l1;
            gm_b16_8 t93;
            GM_ST(void *, (uint8_t *)&t93, (void *)(gm_slbnluika7poc));
            GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(10));
            uint8_t t94 = (gm_eq0iqiubfm7e(((uint8_t *)&t92), ((uint8_t *)&t93)));
            if (!t94) {
                goto gm_lb12;
            }
            gm_trqfvmjtt4sij t95;
            gm_f_list_nof7vfj((void *)&t95, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l17 = t95;
            gm_t88rcucg1b7uk t96 = gm_l6;
            gm_t88rcucg1b7uk t97 = gm_l5;
            gm_t88rcucg1b7uk t98 = gm_l5;
            gm_t88rcucg1b7uk t99 = gm_l5;
            gm_t3f48nlotlk49 t100;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 0), t96);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 4), t97);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 8), t98);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 12), t99);
            gm_l18 = t100;
            void * t101 = (void *)((uint8_t *)&gm_l18);
            uint64_t t102 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t103;
            GM_ST(void *, (uint8_t *)&t103, (void *)(((uint8_t *)t101 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(t102));
            gm_l19 = t103;
            gm_l20 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t104 = gm_l20;
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint8_t t106 = (t104 < t105);
                    if (!t106) {
                        goto gm_lb13;
                    }
                    {
                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l19));
                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                        uint64_t t109 = gm_l20;
                        {
                            {
                                gm_t88rcucg1b7uk t110 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t107) + (uintptr_t)t109 * 4));
                                gm_l21 = t110;
                                void * t111 = (void *)((uint8_t *)&F.l17);
                                gm_t88rcucg1b7uk t112 = gm_l21;
                                gm_b0_1 t113 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 206, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t114 = gm_l20;
                    uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                    gm_l20 = t115;
                }
            }
gm_lb13:;
            gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
            gm_l7 = t116;
            gm_t15hmfia7l7vj t117;
            GM_ST(uint8_t, (uint8_t *)&t117 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t117 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t117 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t117 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)80ULL));
            gm_l8 = t117;
            void * t118 = gm_l4;
            gm_t88rcucg1b7uk t119 = gm_l6;
            gm_t88rcucg1b7uk t120 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t118, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t120;
            goto gm_lb1;
        }
gm_lb12:;
        {
            gm_b16_8 t121 = gm_l1;
            gm_b16_8 t122;
            GM_ST(void *, (uint8_t *)&t122, (void *)(gm_svu77b52s0646));
            GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(9));
            uint8_t t123 = (gm_eq0iqiubfm7e(((uint8_t *)&t121), ((uint8_t *)&t122)));
            if (!t123) {
                goto gm_lb18;
            }
            gm_t88rcucg1b7uk t124 = gm_l6;
            gm_t88rcucg1b7uk t125 = gm_l5;
            gm_b16_8 t126 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t124, t125);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t126;
            gm_t15hmfia7l7vj t127;
            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t127 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)81ULL));
            gm_l8 = t127;
            gm_t88rcucg1b7uk t128 = gm_l6;
            gm_l9 = t128;
            goto gm_lb1;
        }
gm_lb18:;
        {
            {
                {
                    gm_b16_8 t129 = gm_l1;
                    gm_b16_8 t130;
                    GM_ST(void *, (uint8_t *)&t130, (void *)(gm_sjshc9nnj97ck));
                    GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(13));
                    uint8_t t131 = (gm_eq0iqiubfm7e(((uint8_t *)&t129), ((uint8_t *)&t130)));
                    if (!t131) {
                        goto gm_lb21;
                    }
                    goto gm_lb20;
                }
gm_lb21:;
                {
                    gm_b16_8 t132 = gm_l1;
                    gm_b16_8 t133;
                    GM_ST(void *, (uint8_t *)&t133, (void *)(gm_snhstdc4fol94));
                    GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(14));
                    uint8_t t134 = (gm_eq0iqiubfm7e(((uint8_t *)&t132), ((uint8_t *)&t133)));
                    if (!t134) {
                        goto gm_lb22;
                    }
                    goto gm_lb20;
                }
gm_lb22:;
                goto gm_lb19;
            }
gm_lb20:;
            gm_trqfvmjtt4sij t135;
            gm_f_list_nof7vfj((void *)&t135, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l22 = t135;
            void * t136 = (void *)((uint8_t *)&F.l22);
            gm_t88rcucg1b7uk t137 = gm_l6;
            gm_b0_1 t138 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t136, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
            gm_l7 = t139;
            gm_b16_8 t140 = gm_l1;
            gm_b16_8 t141;
            GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sjshc9nnj97ck));
            GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(13));
            uint8_t t142 = (gm_eq0iqiubfm7e(((uint8_t *)&t140), ((uint8_t *)&t141)));
            if (t142) {
                gm_t15hmfia7l7vj t143;
                GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t143 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)82ULL));
                gm_l25 = t143;
            } else {
                gm_t15hmfia7l7vj t144;
                GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t144 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t144 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)83ULL));
                gm_l25 = t144;
            }
            gm_t15hmfia7l7vj t145 = gm_l25;
            gm_l8 = t145;
            goto gm_lb1;
        }
gm_lb19:;
        {
            gm_t88rcucg1b7uk t146 = gm_l6;
            gm_t88rcucg1b7uk t147 = gm_l5;
            gm_t88rcucg1b7uk t148 = gm_l5;
            gm_b16_8 t149 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t146, t147, t148);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t149;
            goto gm_lb1;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 190, 5);
    }
gm_lb1:;
    {
        void * t150 = gm_l0;
        gm_b16_8 t151 = gm_l7;
        gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
        gm_b16_8 t153 = gm_l2;
        gm_f_coerced_args_csd6vvs((void *)&gm_l26, (void *)NULL, cx, NULL, t150, t152, t153);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t154 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
    if (t154) {
        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
        gm_l23 = t155;
    } else {
        void * t156 = gm_l0;
        void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
        gm_tl874t2atnlh3 t158 = gm_l3;
        void * t159 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t157, t158);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t159;
        goto gm_fret;
    }
    {
        gm_t88rcucg1b7uk t160 = gm_l9;
        gm_t15hmfia7l7vj t161 = gm_l8;
        gm_b16_8 t162 = gm_l23;
        gm_tljc3t68rn7vt t163;
        GM_ST(uint32_t, (uint8_t *)&t163 + 12, 0);
        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t163 + 0), t161);
        GM_ST(gm_b16_8, ((uint8_t *)&t163 + 16), t162);
        gm_tl874t2atnlh3 t164 = gm_l3;
        gm_t2utdmquh0c0o t165;
        GM_ST(uint8_t, (uint8_t *)&t165 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t165 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t165 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t165 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t165 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t165 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t165 + 8), t163);
        void * t166 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t160, &t165, t164);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t166;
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
__attribute__((aligned(4))) void * gm_f_heap_intrinsic_rbu92n5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_heap_intrinsic_rbu92n5 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* usize_ty */
    gm_t88rcucg1b7uk gm_l6; /* bytes */
    gm_b16_8 gm_l7; /* params */
    gm_t15hmfia7l7vj gm_l8; /* op */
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
    gm_b16_8 gm_l23; /* vals */
    GM_STACK_CHECK(&F, 1780u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t15hmfia7l7vj gm_l24;
    gm_t15hmfia7l7vj gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    void * t27 = (void *)(((uint8_t *)t26) + 8);
    gm_l4 = t27;
    void * t28 = gm_l4;
    gm_t88rcucg1b7uk t29 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t29;
    {
        void * t30 = gm_l4;
        void * t31 = gm_l4;
        gm_t88rcucg1b7uk t32 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t31, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbngattl1fo51 t33;
        GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t33 + 4), t32);
        gm_tlehlk3mrhb8h t34;
        memset(&t34, 0, sizeof t34);
        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)9ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t34 + 8), t33);
        gm_t88rcucg1b7uk t35 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t30, &t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t35;
    }
    gm_b16_8 t36 = gm_f_empty_slice_rcd2jln();
    gm_l7 = t36;
    gm_t15hmfia7l7vj t37;
    GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t37 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)79ULL));
    gm_l8 = t37;
    void * t38 = gm_l4;
    gm_t88rcucg1b7uk t39 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t38);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t39;
    {
        {
            {
                {
                    gm_b16_8 t40 = gm_l1;
                    gm_b16_8 t41;
                    GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sus2pjl36h2nd));
                    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(9));
                    uint8_t t42 = (gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
                    if (!t42) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t43 = gm_l1;
                    gm_b16_8 t44;
                    GM_ST(void *, (uint8_t *)&t44, (void *)(gm_sd0rfmo1vm5au));
                    GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(11));
                    uint8_t t45 = (gm_eq0iqiubfm7e(((uint8_t *)&t43), ((uint8_t *)&t44)));
                    if (!t45) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            {
                void * t46 = gm_l4;
                gm_tlehlk3mrhb8h t47;
                memset(&t47, 0, sizeof t47);
                GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)7ULL));
                gm_t88rcucg1b7uk t48 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t46, &t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t48;
            }
            void * t49 = gm_l4;
            gm_t88rcucg1b7uk t50 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t49, ((uint8_t)0), ((uint16_t)32ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t50;
            {
                gm_trqfvmjtt4sij t51;
                gm_f_list_nof7vfj_sso7d0d((void *)&t51, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l12 = t51;
            }
            {
                gm_t88rcucg1b7uk t52 = gm_l6;
                gm_t88rcucg1b7uk t53 = gm_l10;
                gm_t88rcucg1b7uk t54 = gm_l10;
                void * t55 = gm_l4;
                gm_t88rcucg1b7uk t56 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t88rcucg1b7uk t57 = gm_l11;
                gm_t88rcucg1b7uk t58 = gm_l11;
                gm_tkfae4jn3ufjc t59;
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 0), t52);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 4), t53);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 8), t54);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 12), t56);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 16), t57);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t59 + 20), t58);
                gm_l13 = t59;
            }
            void * t60 = (void *)((uint8_t *)&gm_l13);
            uint64_t t61 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t62;
            GM_ST(void *, (uint8_t *)&t62, (void *)(((uint8_t *)t60 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(t61));
            gm_l14 = t62;
            gm_l15 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t63 = gm_l15;
                    uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                    uint8_t t65 = (t63 < t64);
                    if (!t65) {
                        goto gm_lb6;
                    }
                    {
                        void * t66 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t68 = gm_l15;
                        {
                            {
                                gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t66) + (uintptr_t)t68 * 4));
                                gm_l16 = t69;
                                void * t70 = (void *)((uint8_t *)&F.l12);
                                gm_t88rcucg1b7uk t71 = gm_l16;
                                gm_b0_1 t72 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t70, t71);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 195, 13);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t73 = gm_l15;
                    uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
                    gm_l15 = t74;
                }
            }
gm_lb6:;
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
            gm_l7 = t75;
            gm_b16_8 t76 = gm_l1;
            gm_b16_8 t77;
            GM_ST(void *, (uint8_t *)&t77, (void *)(gm_sus2pjl36h2nd));
            GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(9));
            uint8_t t78 = (gm_eq0iqiubfm7e(((uint8_t *)&t76), ((uint8_t *)&t77)));
            if (t78) {
                gm_t15hmfia7l7vj t79;
                GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t79 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t79 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t79 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)84ULL));
                gm_l24 = t79;
            } else {
                gm_t15hmfia7l7vj t80;
                GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t80 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)85ULL));
                gm_l24 = t80;
            }
            gm_t15hmfia7l7vj t81 = gm_l24;
            gm_l8 = t81;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t82 = gm_l1;
            gm_b16_8 t83;
            GM_ST(void *, (uint8_t *)&t83, (void *)(gm_s6h791v5191sh));
            GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(10));
            uint8_t t84 = (gm_eq0iqiubfm7e(((uint8_t *)&t82), ((uint8_t *)&t83)));
            if (!t84) {
                goto gm_lb11;
            }
            gm_t88rcucg1b7uk t85 = gm_l5;
            gm_t88rcucg1b7uk t86 = gm_l5;
            gm_b16_8 t87 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t85, t86);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t87;
            gm_t15hmfia7l7vj t88;
            GM_ST(uint8_t, (uint8_t *)&t88 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t88 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t88 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)78ULL));
            gm_l8 = t88;
            void * t89 = gm_l4;
            gm_t88rcucg1b7uk t90 = gm_l6;
            gm_t88rcucg1b7uk t91 = gm_f_optional_rh6okj3_sso7d0d((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t91;
            goto gm_lb1;
        }
gm_lb11:;
        {
            gm_b16_8 t92 = gm_l1;
            gm_b16_8 t93;
            GM_ST(void *, (uint8_t *)&t93, (void *)(gm_slbnluika7poc));
            GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(10));
            uint8_t t94 = (gm_eq0iqiubfm7e(((uint8_t *)&t92), ((uint8_t *)&t93)));
            if (!t94) {
                goto gm_lb12;
            }
            gm_trqfvmjtt4sij t95;
            gm_f_list_nof7vfj_sso7d0d((void *)&t95, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l17 = t95;
            gm_t88rcucg1b7uk t96 = gm_l6;
            gm_t88rcucg1b7uk t97 = gm_l5;
            gm_t88rcucg1b7uk t98 = gm_l5;
            gm_t88rcucg1b7uk t99 = gm_l5;
            gm_t3f48nlotlk49 t100;
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 0), t96);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 4), t97);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 8), t98);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t100 + 12), t99);
            gm_l18 = t100;
            void * t101 = (void *)((uint8_t *)&gm_l18);
            uint64_t t102 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t103;
            GM_ST(void *, (uint8_t *)&t103, (void *)(((uint8_t *)t101 + (uintptr_t)((uint64_t)0ULL) * 4)));
            GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(t102));
            gm_l19 = t103;
            gm_l20 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t104 = gm_l20;
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    uint8_t t106 = (t104 < t105);
                    if (!t106) {
                        goto gm_lb13;
                    }
                    {
                        void * t107 = GM_LD(void *, ((uint8_t *)&gm_l19));
                        uint64_t t108 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                        uint64_t t109 = gm_l20;
                        {
                            {
                                gm_t88rcucg1b7uk t110 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t107) + (uintptr_t)t109 * 4));
                                gm_l21 = t110;
                                void * t111 = (void *)((uint8_t *)&F.l17);
                                gm_t88rcucg1b7uk t112 = gm_l21;
                                gm_b0_1 t113 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t111, t112);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 206, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t114 = gm_l20;
                    uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
                    gm_l20 = t115;
                }
            }
gm_lb13:;
            gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
            gm_l7 = t116;
            gm_t15hmfia7l7vj t117;
            GM_ST(uint8_t, (uint8_t *)&t117 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t117 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t117 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t117 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)80ULL));
            gm_l8 = t117;
            void * t118 = gm_l4;
            gm_t88rcucg1b7uk t119 = gm_l6;
            gm_t88rcucg1b7uk t120 = gm_f_optional_rh6okj3_sso7d0d((void *)NULL, cx, NULL, t118, t119);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t120;
            goto gm_lb1;
        }
gm_lb12:;
        {
            gm_b16_8 t121 = gm_l1;
            gm_b16_8 t122;
            GM_ST(void *, (uint8_t *)&t122, (void *)(gm_svu77b52s0646));
            GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(9));
            uint8_t t123 = (gm_eq0iqiubfm7e(((uint8_t *)&t121), ((uint8_t *)&t122)));
            if (!t123) {
                goto gm_lb18;
            }
            gm_t88rcucg1b7uk t124 = gm_l6;
            gm_t88rcucg1b7uk t125 = gm_l5;
            gm_b16_8 t126 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t124, t125);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t126;
            gm_t15hmfia7l7vj t127;
            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&t127 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)81ULL));
            gm_l8 = t127;
            gm_t88rcucg1b7uk t128 = gm_l6;
            gm_l9 = t128;
            goto gm_lb1;
        }
gm_lb18:;
        {
            {
                {
                    gm_b16_8 t129 = gm_l1;
                    gm_b16_8 t130;
                    GM_ST(void *, (uint8_t *)&t130, (void *)(gm_sjshc9nnj97ck));
                    GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(13));
                    uint8_t t131 = (gm_eq0iqiubfm7e(((uint8_t *)&t129), ((uint8_t *)&t130)));
                    if (!t131) {
                        goto gm_lb21;
                    }
                    goto gm_lb20;
                }
gm_lb21:;
                {
                    gm_b16_8 t132 = gm_l1;
                    gm_b16_8 t133;
                    GM_ST(void *, (uint8_t *)&t133, (void *)(gm_snhstdc4fol94));
                    GM_ST(uintptr_t, (uint8_t *)&t133 + 8, (uintptr_t)(14));
                    uint8_t t134 = (gm_eq0iqiubfm7e(((uint8_t *)&t132), ((uint8_t *)&t133)));
                    if (!t134) {
                        goto gm_lb22;
                    }
                    goto gm_lb20;
                }
gm_lb22:;
                goto gm_lb19;
            }
gm_lb20:;
            gm_trqfvmjtt4sij t135;
            gm_f_list_nof7vfj_sso7d0d((void *)&t135, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l22 = t135;
            void * t136 = (void *)((uint8_t *)&F.l22);
            gm_t88rcucg1b7uk t137 = gm_l6;
            gm_b0_1 t138 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t136, t137);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
            gm_l7 = t139;
            gm_b16_8 t140 = gm_l1;
            gm_b16_8 t141;
            GM_ST(void *, (uint8_t *)&t141, (void *)(gm_sjshc9nnj97ck));
            GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(13));
            uint8_t t142 = (gm_eq0iqiubfm7e(((uint8_t *)&t140), ((uint8_t *)&t141)));
            if (t142) {
                gm_t15hmfia7l7vj t143;
                GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t143 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)82ULL));
                gm_l25 = t143;
            } else {
                gm_t15hmfia7l7vj t144;
                GM_ST(uint8_t, (uint8_t *)&t144 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t144 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t144 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t144 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)83ULL));
                gm_l25 = t144;
            }
            gm_t15hmfia7l7vj t145 = gm_l25;
            gm_l8 = t145;
            goto gm_lb1;
        }
gm_lb19:;
        {
            gm_t88rcucg1b7uk t146 = gm_l6;
            gm_t88rcucg1b7uk t147 = gm_l5;
            gm_t88rcucg1b7uk t148 = gm_l5;
            gm_b16_8 t149 = gm_f_tys3_rfsl91n_sso7d0d((void *)NULL, cx, NULL, t146, t147, t148);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t149;
            goto gm_lb1;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 190, 5);
    }
gm_lb1:;
    {
        void * t150 = gm_l0;
        gm_b16_8 t151 = gm_l7;
        gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
        gm_b16_8 t153 = gm_l2;
        gm_f_coerced_args_csd6vvs_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t150, t152, t153);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t154 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
    if (t154) {
        gm_b16_8 t155 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
        gm_l23 = t155;
    } else {
        void * t156 = gm_l0;
        void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
        gm_tl874t2atnlh3 t158 = gm_l3;
        void * t159 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t157, t158);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t159;
        goto gm_fret;
    }
    {
        gm_t88rcucg1b7uk t160 = gm_l9;
        gm_t15hmfia7l7vj t161 = gm_l8;
        gm_b16_8 t162 = gm_l23;
        gm_tljc3t68rn7vt t163;
        GM_ST(uint32_t, (uint8_t *)&t163 + 12, 0);
        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t163 + 0), t161);
        GM_ST(gm_b16_8, ((uint8_t *)&t163 + 16), t162);
        gm_tl874t2atnlh3 t164 = gm_l3;
        gm_t2utdmquh0c0o t165;
        GM_ST(uint8_t, (uint8_t *)&t165 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t165 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t165 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t165 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t165 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t165 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t165 + 8), t163);
        void * t166 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t160, &t165, t164);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t166;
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
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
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
                                        gm_b0_1 t47 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t42, &(*(gm_tu9od693vb52r *)((uint8_t *)t46)));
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
                                if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srclbrqcr0vjbu7, 135, 14);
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
                                    gm_b0_1 t62 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t57, &(*(gm_tu9od693vb52r *)((uint8_t *)t61)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t63 = gm_l0;
                            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 384));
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
                    gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 129, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l7;
            uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t68;
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a2) + 24));
        gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)a2));
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_t15hmfia7l7vj t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
        GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t72 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)76ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 4), t70);
        gm_tljc3t68rn7vt t73;
        GM_ST(uint32_t, (uint8_t *)&t73 + 12, 0);
        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 0), t72);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        gm_tl874t2atnlh3 t74 = gm_l4;
        gm_t2utdmquh0c0o t75;
        GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t75 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t75 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t75 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t75 + 8), t73);
        void * t76 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t69, &t75, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t76;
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
__attribute__((aligned(4))) void * gm_f_sys_intrinsic_abk2fag_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4) {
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
        gm_b16_8 t19 = gm_f_format_c6vg145_sso7d0d((void *)NULL, cx, NULL, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_b0_1 t21 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t14, t15, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        gm_tl874t2atnlh3 t24 = gm_l4;
        void * t25 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t25;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t26;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t26, (void *)NULL, cx, NULL);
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
                                        void * t46 = gm_f_thread_entry_arg_ntrv19l_sso7d0d((void *)NULL, cx, NULL, t43, t44);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t47 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t42, &(*(gm_tu9od693vb52r *)((uint8_t *)t46)));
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
                                if ((uintptr_t)t50 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t50, t49, gm_srclbrqcr0vjbu7, 135, 14);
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
                                void * t56 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t52, t53, t55);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l11 = t56;
                                {
                                    void * t57 = (void *)((uint8_t *)&F.l5);
                                    void * t58 = gm_l0;
                                    void * t59 = gm_l11;
                                    gm_t88rcucg1b7uk t60 = gm_l10;
                                    void * t61 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t58, t59, t60);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t62 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t57, &(*(gm_tu9od693vb52r *)((uint8_t *)t61)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t63 = gm_l0;
                            void * t64 = GM_LD(void *, (((uint8_t *)t63) + 384));
                            gm_tl874t2atnlh3 t65 = gm_l4;
                            void * t66 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t64, t65);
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
                    gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 129, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t67 = gm_l7;
            uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t68;
        }
    }
gm_lb1:;
    {
        gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)a2) + 24));
        gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)a2));
        gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_t15hmfia7l7vj t72;
        GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
        GM_ST(uint8_t, (uint8_t *)&t72 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t72 + 6, 0);
        GM_ST(uint32_t, (uint8_t *)&t72 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)76ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 4), t70);
        gm_tljc3t68rn7vt t73;
        GM_ST(uint32_t, (uint8_t *)&t73 + 12, 0);
        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t73 + 0), t72);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        gm_tl874t2atnlh3 t74 = gm_l4;
        gm_t2utdmquh0c0o t75;
        GM_ST(uint8_t, (uint8_t *)&t75 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t75 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t75 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t75 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t75 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t75 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)34ULL));
        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t75 + 8), t73);
        void * t76 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t69, &t75, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t76;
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
    gm_taari1s0m51a7 gm_l2; /* found */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l6; /* op */
    gm_t9qkh0rsooc8d gm_l7; /* op */
    gm_t88rcucg1b7uk gm_l8; /* i64_ty */
    gm_t88rcucg1b7uk gm_l9; /* u64_ty */
    gm_t88rcucg1b7uk gm_l10; /* u32_ty */
    gm_t88rcucg1b7uk gm_l11; /* u16_ty */
    gm_t88rcucg1b7uk gm_l12; /* u8_ty */
    gm_t88rcucg1b7uk gm_l13; /* buf */
    gm_t88rcucg1b7uk gm_l14; /* string_ty */
    gm_t88rcucg1b7uk gm_l15; /* raw */
    gm_t88rcucg1b7uk gm_l16; /* unit */
    gm_t88rcucg1b7uk gm_l17; /* stat_buf */
    gm_b16_8 gm_l18; /* none */
    gm_t88rcucg1b7uk gm_l19; /* strs */
    GM_STACK_CHECK(&F, 4351u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t33n0l69h606q gm_l20;
    {
        gm_taari1s0m51a7 t64;
        memset(&t64, 0, sizeof t64);
        gm_l2 = t64;
        gm_t9qkh0rsooc8d t65;
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
        gm_t9qkh0rsooc8d t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)1ULL));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)2ULL));
        gm_t9qkh0rsooc8d t68;
        GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t69;
        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)4ULL));
        gm_t9qkh0rsooc8d t70;
        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)5ULL));
        gm_t9qkh0rsooc8d t71;
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)6ULL));
        gm_t9qkh0rsooc8d t72;
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t73;
        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)8ULL));
        gm_t9qkh0rsooc8d t74;
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t75;
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)10ULL));
        gm_t9qkh0rsooc8d t76;
        GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t77;
        GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)13ULL));
        gm_t9qkh0rsooc8d t79;
        GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)14ULL));
        gm_t9qkh0rsooc8d t80;
        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)15ULL));
        gm_t9qkh0rsooc8d t81;
        GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)16ULL));
        gm_t9qkh0rsooc8d t82;
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)17ULL));
        gm_t9qkh0rsooc8d t83;
        GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)18ULL));
        gm_t9qkh0rsooc8d t84;
        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)19ULL));
        gm_t9qkh0rsooc8d t85;
        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)20ULL));
        gm_t9qkh0rsooc8d t86;
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)21ULL));
        gm_t9qkh0rsooc8d t87;
        GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)22ULL));
        gm_t9qkh0rsooc8d t88;
        GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)23ULL));
        gm_t9qkh0rsooc8d t89;
        GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)24ULL));
        gm_t9qkh0rsooc8d t90;
        GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)25ULL));
        gm_t9qkh0rsooc8d t91;
        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)26ULL));
        gm_t9qkh0rsooc8d t92;
        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)27ULL));
        gm_t9qkh0rsooc8d t93;
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)28ULL));
        gm_t9qkh0rsooc8d t94;
        GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)29ULL));
        gm_t9qkh0rsooc8d t95;
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)30ULL));
        gm_t9qkh0rsooc8d t96;
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)31ULL));
        gm_t9qkh0rsooc8d t97;
        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)32ULL));
        gm_t9qkh0rsooc8d t98;
        GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)33ULL));
        gm_t9qkh0rsooc8d t99;
        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)34ULL));
        gm_t9qkh0rsooc8d t100;
        GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)35ULL));
        gm_t9qkh0rsooc8d t101;
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)36ULL));
        gm_t9qkh0rsooc8d t102;
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)37ULL));
        gm_t9qkh0rsooc8d t103;
        GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)38ULL));
        gm_t9qkh0rsooc8d t104;
        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)39ULL));
        gm_t9qkh0rsooc8d t105;
        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)40ULL));
        gm_t9qkh0rsooc8d t106;
        GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)41ULL));
        gm_t9qkh0rsooc8d t107;
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)42ULL));
        gm_t9qkh0rsooc8d t108;
        GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)43ULL));
        gm_t9qkh0rsooc8d t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)44ULL));
        gm_t9qkh0rsooc8d t110;
        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)45ULL));
        gm_t9qkh0rsooc8d t111;
        GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)46ULL));
        gm_t9qkh0rsooc8d t112;
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)47ULL));
        gm_t9qkh0rsooc8d t113;
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)48ULL));
        gm_t9qkh0rsooc8d t114;
        GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)49ULL));
        gm_t9qkh0rsooc8d t115;
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)50ULL));
        gm_t9qkh0rsooc8d t116;
        GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)51ULL));
        gm_t9qkh0rsooc8d t117;
        GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)52ULL));
        gm_t9qkh0rsooc8d t118;
        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)53ULL));
        gm_t9qkh0rsooc8d t119;
        GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t120;
        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)55ULL));
        gm_t5kdmrivid97p t121;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 0), t65);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 1), t66);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 2), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 3), t68);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 4), t69);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 5), t70);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 6), t71);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 7), t72);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 8), t73);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 9), t74);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 10), t75);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 11), t76);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 12), t77);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 13), t78);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 14), t79);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 15), t80);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 16), t81);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 17), t82);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 18), t83);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 19), t84);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 20), t85);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 21), t86);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 22), t87);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 23), t88);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 24), t89);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 25), t90);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 26), t91);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 27), t92);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 28), t93);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 29), t94);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 30), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 31), t96);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 32), t97);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 33), t98);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 34), t99);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 35), t100);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 36), t101);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 37), t102);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 38), t103);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 39), t104);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 40), t105);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 41), t106);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 42), t107);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 43), t108);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 44), t109);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 45), t110);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 46), t111);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 47), t112);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 48), t113);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 49), t114);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 50), t115);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 51), t116);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 52), t117);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 53), t118);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 54), t119);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 55), t120);
        F.l3 = t121;
        void * t122 = (void *)((uint8_t *)&F.l3);
        uint64_t t123 = ((uintptr_t)((uint64_t)56ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t124;
        GM_ST(void *, (uint8_t *)&t124, (void *)(((uint8_t *)t122 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(t123));
        gm_l4 = t124;
        gm_l5 = ((uint64_t)0ULL);
    }
    {
        {
            for (;;) {
                uint64_t t125 = gm_l5;
                uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t127 = (t125 < t126);
                if (!t127) {
                    goto gm_lb1;
                }
                {
                    void * t128 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t130 = gm_l5;
                    {
                        {
                            gm_t9qkh0rsooc8d t131 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t128) + (uintptr_t)t130 * 1));
                            gm_l6 = t131;
                            gm_t9qkh0rsooc8d t132 = gm_l6;
                            gm_b16_8 t133 = gm_f_sys_name_pcdoujk(t132);
                            gm_b16_8 t134 = gm_l1;
                            uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                            if (t135) {
                                gm_t9qkh0rsooc8d t136 = gm_l6;
                                gm_taari1s0m51a7 t137;
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t137), t136);
                                ((uint8_t *)&t137)[1] = 1;
                                gm_l2 = t137;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 44, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t138 = gm_l5;
                uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t139;
            }
        }
gm_lb1:;
        uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
        if (t140) {
            gm_t9qkh0rsooc8d t141 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l2));
            gm_l7 = t141;
        } else {
            memset(&(*(gm_t33n0l69h606q *)gm_out), 0, sizeof (*(gm_t33n0l69h606q *)gm_out));
            goto gm_fdone;
        }
        void * t142 = gm_l0;
        gm_t88rcucg1b7uk t143 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t142, ((uint8_t)1), ((uint16_t)64ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t143;
        void * t144 = gm_l0;
        gm_t88rcucg1b7uk t145 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t144, ((uint8_t)0), ((uint16_t)64ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t145;
        void * t146 = gm_l0;
        gm_t88rcucg1b7uk t147 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t146, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t147;
        void * t148 = gm_l0;
        gm_t88rcucg1b7uk t149 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t148, ((uint8_t)0), ((uint16_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t149;
        void * t150 = gm_l0;
        gm_t88rcucg1b7uk t151 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t150, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t151;
        void * t152 = gm_l0;
        gm_t88rcucg1b7uk t153 = gm_l12;
        gm_tbngattl1fo51 t154;
        GM_ST(uint8_t, (uint8_t *)&t154 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t154 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t154 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t154 + 4), t153);
        gm_tlehlk3mrhb8h t155;
        memset(&t155, 0, sizeof t155);
        GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)10ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t155 + 8), t154);
        gm_t88rcucg1b7uk t156 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t152, &t155);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t156;
        void * t157 = gm_l0;
        gm_t88rcucg1b7uk t158 = gm_f_string_ty_j74ff0o((void *)NULL, cx, NULL, t157);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t158;
        void * t159 = gm_l0;
        gm_tlehlk3mrhb8h t160;
        memset(&t160, 0, sizeof t160);
        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)7ULL));
        gm_t88rcucg1b7uk t161 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t159, &t160);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t161;
        void * t162 = gm_l0;
        gm_t88rcucg1b7uk t163 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t162);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t163;
    }
    {
        void * t164 = gm_l0;
        gm_t88rcucg1b7uk t165 = gm_l8;
        gm_tbngattl1fo51 t166;
        GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t166 + 4), t165);
        gm_tlehlk3mrhb8h t167;
        memset(&t167, 0, sizeof t167);
        GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)10ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t167 + 8), t166);
        gm_t88rcucg1b7uk t168 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t164, &t167);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t168;
        gm_b16_8 t169 = gm_f_empty_slice_rcd2jln();
        gm_l18 = t169;
        {
            {
                {
                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)0ULL));
                    if (!t171) {
                        goto gm_lb7;
                    }
                    {
                        gm_t88rcucg1b7uk t172 = gm_l13;
                        gm_t9qkh0rsooc8d t173;
                        GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)0ULL));
                        gm_b16_8 t174 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t172);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t175 = gm_l8;
                        gm_tjbmaq4d1oucg t176;
                        GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t176 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 0), t173);
                        GM_ST(gm_b16_8, ((uint8_t *)&t176 + 8), t174);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t176 + 24), t175);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t176);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)1ULL));
                    if (!t178) {
                        goto gm_lb8;
                    }
                    {
                        gm_b16_8 t179 = gm_l18;
                        gm_t88rcucg1b7uk t180 = gm_l9;
                        gm_t9qkh0rsooc8d t181;
                        GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)1ULL));
                        gm_tjbmaq4d1oucg t182;
                        GM_ST(uint8_t, (uint8_t *)&t182 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t182 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t182 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t182 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t182 + 0), t181);
                        GM_ST(gm_b16_8, ((uint8_t *)&t182 + 8), t179);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t182 + 24), t180);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t182);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t184 = (uint8_t)(t183 == ((uint8_t)2ULL));
                    if (!t184) {
                        goto gm_lb9;
                    }
                    {
                        gm_b16_8 t185 = gm_l18;
                        gm_t88rcucg1b7uk t186 = gm_l8;
                        gm_t9qkh0rsooc8d t187;
                        GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)2ULL));
                        gm_tjbmaq4d1oucg t188;
                        GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t188 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t188 + 0), t187);
                        GM_ST(gm_b16_8, ((uint8_t *)&t188 + 8), t185);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t188 + 24), t186);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t188);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t190 = (uint8_t)(t189 == ((uint8_t)3ULL));
                    if (!t190) {
                        goto gm_lb10;
                    }
                    {
                        gm_t88rcucg1b7uk t191 = gm_l9;
                        gm_t9qkh0rsooc8d t192;
                        GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)3ULL));
                        gm_b16_8 t193 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t191);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t194 = gm_l16;
                        gm_tjbmaq4d1oucg t195;
                        GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t195 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t195 + 0), t192);
                        GM_ST(gm_b16_8, ((uint8_t *)&t195 + 8), t193);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t195 + 24), t194);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t195);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)4ULL));
                    if (!t197) {
                        goto gm_lb11;
                    }
                    {
                        gm_t88rcucg1b7uk t198 = gm_l13;
                        gm_t9qkh0rsooc8d t199;
                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)4ULL));
                        gm_b16_8 t200 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t201 = gm_l16;
                        gm_tjbmaq4d1oucg t202;
                        GM_ST(uint8_t, (uint8_t *)&t202 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t202 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t202 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t202 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t202 + 0), t199);
                        GM_ST(gm_b16_8, ((uint8_t *)&t202 + 8), t200);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t202 + 24), t201);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t202);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb11:;
                {
                    uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t204 = (uint8_t)(t203 == ((uint8_t)5ULL));
                    if (!t204) {
                        goto gm_lb12;
                    }
                    {
                        gm_t88rcucg1b7uk t205 = gm_l14;
                        gm_t88rcucg1b7uk t206 = gm_l10;
                        gm_t9qkh0rsooc8d t207;
                        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)5ULL));
                        gm_b16_8 t208 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t205, t206);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t209 = gm_l8;
                        gm_tjbmaq4d1oucg t210;
                        GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t210 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t210 + 0), t207);
                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 8), t208);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t210 + 24), t209);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t210);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t212 = (uint8_t)(t211 == ((uint8_t)6ULL));
                    if (!t212) {
                        goto gm_lb13;
                    }
                    {
                        gm_t88rcucg1b7uk t213 = gm_l8;
                        gm_t9qkh0rsooc8d t214;
                        GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)6ULL));
                        gm_b16_8 t215 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t213);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t216 = gm_l8;
                        gm_tjbmaq4d1oucg t217;
                        GM_ST(uint8_t, (uint8_t *)&t217 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t217 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t217 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t217 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t217 + 0), t214);
                        GM_ST(gm_b16_8, ((uint8_t *)&t217 + 8), t215);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t217 + 24), t216);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t217);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)7ULL));
                    if (!t219) {
                        goto gm_lb14;
                    }
                    {
                        gm_t88rcucg1b7uk t220 = gm_l8;
                        gm_t88rcucg1b7uk t221 = gm_l13;
                        gm_t9qkh0rsooc8d t222;
                        GM_ST(uint8_t, ((uint8_t *)&t222 + 0), ((uint8_t)7ULL));
                        gm_b16_8 t223 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t220, t221);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t224 = gm_l8;
                        gm_tjbmaq4d1oucg t225;
                        GM_ST(uint8_t, (uint8_t *)&t225 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t225 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t225 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t225 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t225 + 0), t222);
                        GM_ST(gm_b16_8, ((uint8_t *)&t225 + 8), t223);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t225 + 24), t224);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t225);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb14:;
                {
                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t227 = (uint8_t)(t226 == ((uint8_t)8ULL));
                    if (!t227) {
                        goto gm_lb15;
                    }
                    {
                        gm_t88rcucg1b7uk t228 = gm_l8;
                        gm_t88rcucg1b7uk t229 = gm_l14;
                        gm_t9qkh0rsooc8d t230;
                        GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)8ULL));
                        gm_b16_8 t231 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t228, t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t232 = gm_l8;
                        gm_tjbmaq4d1oucg t233;
                        GM_ST(uint8_t, (uint8_t *)&t233 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t233 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t233 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t233 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t233 + 0), t230);
                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 8), t231);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t233 + 24), t232);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t233);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb15:;
                {
                    uint8_t t234 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t235 = (uint8_t)(t234 == ((uint8_t)9ULL));
                    if (!t235) {
                        goto gm_lb16;
                    }
                    {
                        gm_t88rcucg1b7uk t236 = gm_l8;
                        gm_t88rcucg1b7uk t237 = gm_l8;
                        gm_t88rcucg1b7uk t238 = gm_l10;
                        gm_t9qkh0rsooc8d t239;
                        GM_ST(uint8_t, ((uint8_t *)&t239 + 0), ((uint8_t)9ULL));
                        gm_b16_8 t240 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t236, t237, t238);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t241 = gm_l8;
                        gm_tjbmaq4d1oucg t242;
                        GM_ST(uint8_t, (uint8_t *)&t242 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t242 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t242 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t242 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t242 + 0), t239);
                        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 8), t240);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t242 + 24), t241);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t242);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb16:;
                {
                    uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t244 = (uint8_t)(t243 == ((uint8_t)10ULL));
                    if (!t244) {
                        goto gm_lb17;
                    }
                    {
                        gm_t88rcucg1b7uk t245 = gm_l14;
                        gm_t88rcucg1b7uk t246 = gm_l17;
                        gm_t9qkh0rsooc8d t247;
                        GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)10ULL));
                        gm_b16_8 t248 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t245, t246);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t249 = gm_l8;
                        gm_tjbmaq4d1oucg t250;
                        GM_ST(uint8_t, (uint8_t *)&t250 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t250 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t250 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t250 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t250 + 0), t247);
                        GM_ST(gm_b16_8, ((uint8_t *)&t250 + 8), t248);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t250 + 24), t249);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t250);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb17:;
                {
                    uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t252 = (uint8_t)(t251 == ((uint8_t)11ULL));
                    if (!t252) {
                        goto gm_lb18;
                    }
                    {
                        gm_t88rcucg1b7uk t253 = gm_l14;
                        gm_t9qkh0rsooc8d t254;
                        GM_ST(uint8_t, ((uint8_t *)&t254 + 0), ((uint8_t)11ULL));
                        gm_b16_8 t255 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t253);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t256 = gm_l8;
                        gm_tjbmaq4d1oucg t257;
                        GM_ST(uint8_t, (uint8_t *)&t257 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t257 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t257 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t257 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t257 + 0), t254);
                        GM_ST(gm_b16_8, ((uint8_t *)&t257 + 8), t255);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t257 + 24), t256);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t257);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)12ULL));
                    if (!t259) {
                        goto gm_lb19;
                    }
                    {
                        gm_t88rcucg1b7uk t260 = gm_l14;
                        gm_t88rcucg1b7uk t261 = gm_l14;
                        gm_t9qkh0rsooc8d t262;
                        GM_ST(uint8_t, ((uint8_t *)&t262 + 0), ((uint8_t)12ULL));
                        gm_b16_8 t263 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t260, t261);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t264 = gm_l8;
                        gm_tjbmaq4d1oucg t265;
                        GM_ST(uint8_t, (uint8_t *)&t265 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t265 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t265 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t265 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t265 + 0), t262);
                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 8), t263);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t265 + 24), t264);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t265);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb19:;
                {
                    uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t267 = (uint8_t)(t266 == ((uint8_t)13ULL));
                    if (!t267) {
                        goto gm_lb20;
                    }
                    {
                        gm_t88rcucg1b7uk t268 = gm_l14;
                        gm_t9qkh0rsooc8d t269;
                        GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)13ULL));
                        gm_b16_8 t270 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t268);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t271 = gm_l8;
                        gm_tjbmaq4d1oucg t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t272 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t272 + 0), t269);
                        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 8), t270);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t272 + 24), t271);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t272);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb20:;
                {
                    uint8_t t273 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)14ULL));
                    if (!t274) {
                        goto gm_lb21;
                    }
                    {
                        gm_t88rcucg1b7uk t275 = gm_l14;
                        gm_t9qkh0rsooc8d t276;
                        GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)14ULL));
                        gm_b16_8 t277 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t275);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t278 = gm_l8;
                        gm_tjbmaq4d1oucg t279;
                        GM_ST(uint8_t, (uint8_t *)&t279 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t279 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t279 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t279 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t279 + 0), t276);
                        GM_ST(gm_b16_8, ((uint8_t *)&t279 + 8), t277);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t279 + 24), t278);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t279);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb21:;
                {
                    uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t281 = (uint8_t)(t280 == ((uint8_t)15ULL));
                    if (!t281) {
                        goto gm_lb22;
                    }
                    {
                        gm_t88rcucg1b7uk t282 = gm_l14;
                        gm_t9qkh0rsooc8d t283;
                        GM_ST(uint8_t, ((uint8_t *)&t283 + 0), ((uint8_t)15ULL));
                        gm_b16_8 t284 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t282);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t285 = gm_l8;
                        gm_tjbmaq4d1oucg t286;
                        GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t286 + 0), t283);
                        GM_ST(gm_b16_8, ((uint8_t *)&t286 + 8), t284);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t286 + 24), t285);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t286);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb22:;
                {
                    uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t288 = (uint8_t)(t287 == ((uint8_t)16ULL));
                    if (!t288) {
                        goto gm_lb23;
                    }
                    {
                        gm_t88rcucg1b7uk t289 = gm_l8;
                        gm_t88rcucg1b7uk t290 = gm_l13;
                        gm_t9qkh0rsooc8d t291;
                        GM_ST(uint8_t, ((uint8_t *)&t291 + 0), ((uint8_t)16ULL));
                        gm_b16_8 t292 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t289, t290);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t293 = gm_l8;
                        gm_tjbmaq4d1oucg t294;
                        GM_ST(uint8_t, (uint8_t *)&t294 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t294 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t294 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t294 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t294 + 0), t291);
                        GM_ST(gm_b16_8, ((uint8_t *)&t294 + 8), t292);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t294 + 24), t293);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t294);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb23:;
                {
                    uint8_t t295 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t296 = (uint8_t)(t295 == ((uint8_t)17ULL));
                    if (!t296) {
                        goto gm_lb24;
                    }
                    {
                        gm_t88rcucg1b7uk t297 = gm_l8;
                        gm_t9qkh0rsooc8d t298;
                        GM_ST(uint8_t, ((uint8_t *)&t298 + 0), ((uint8_t)17ULL));
                        gm_b16_8 t299 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t300 = gm_l8;
                        gm_tjbmaq4d1oucg t301;
                        GM_ST(uint8_t, (uint8_t *)&t301 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t301 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t301 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t301 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t301 + 0), t298);
                        GM_ST(gm_b16_8, ((uint8_t *)&t301 + 8), t299);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t301 + 24), t300);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t301);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t303 = (uint8_t)(t302 == ((uint8_t)18ULL));
                    if (!t303) {
                        goto gm_lb25;
                    }
                    {
                        gm_t88rcucg1b7uk t304 = gm_l14;
                        gm_t88rcucg1b7uk t305 = gm_l17;
                        gm_t9qkh0rsooc8d t306;
                        GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)18ULL));
                        gm_b16_8 t307 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t304, t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t308 = gm_l8;
                        gm_tjbmaq4d1oucg t309;
                        GM_ST(uint8_t, (uint8_t *)&t309 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t309 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t309 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t309 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 0), t306);
                        GM_ST(gm_b16_8, ((uint8_t *)&t309 + 8), t307);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t309 + 24), t308);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t309);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb25:;
                {
                    uint8_t t310 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t311 = (uint8_t)(t310 == ((uint8_t)19ULL));
                    if (!t311) {
                        goto gm_lb26;
                    }
                    {
                        gm_t88rcucg1b7uk t312 = gm_l8;
                        gm_t88rcucg1b7uk t313 = gm_l9;
                        gm_t9qkh0rsooc8d t314;
                        GM_ST(uint8_t, ((uint8_t *)&t314 + 0), ((uint8_t)19ULL));
                        gm_b16_8 t315 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t312, t313);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t316 = gm_l8;
                        gm_tjbmaq4d1oucg t317;
                        GM_ST(uint8_t, (uint8_t *)&t317 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t317 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t317 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t317 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t317 + 0), t314);
                        GM_ST(gm_b16_8, ((uint8_t *)&t317 + 8), t315);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t317 + 24), t316);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t317);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb26:;
                {
                    uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)20ULL));
                    if (!t319) {
                        goto gm_lb27;
                    }
                    {
                        gm_t88rcucg1b7uk t320 = gm_l8;
                        gm_t9qkh0rsooc8d t321;
                        GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)20ULL));
                        gm_b16_8 t322 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t320);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t323 = gm_l8;
                        gm_tjbmaq4d1oucg t324;
                        GM_ST(uint8_t, (uint8_t *)&t324 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t324 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t324 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t324 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t324 + 0), t321);
                        GM_ST(gm_b16_8, ((uint8_t *)&t324 + 8), t322);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t324 + 24), t323);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t324);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb27:;
                {
                    uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t326 = (uint8_t)(t325 == ((uint8_t)21ULL));
                    if (!t326) {
                        goto gm_lb28;
                    }
                    {
                        gm_t88rcucg1b7uk t327 = gm_l13;
                        gm_t9qkh0rsooc8d t328;
                        GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)21ULL));
                        gm_b16_8 t329 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t327);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t330 = gm_l8;
                        gm_tjbmaq4d1oucg t331;
                        GM_ST(uint8_t, (uint8_t *)&t331 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t331 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t331 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t331 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t331 + 0), t328);
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 8), t329);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t331 + 24), t330);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t331);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb28:;
                {
                    uint8_t t332 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t333 = (uint8_t)(t332 == ((uint8_t)22ULL));
                    if (!t333) {
                        goto gm_lb29;
                    }
                    {
                        gm_t88rcucg1b7uk t334 = gm_l14;
                        gm_t88rcucg1b7uk t335 = gm_l13;
                        gm_t9qkh0rsooc8d t336;
                        GM_ST(uint8_t, ((uint8_t *)&t336 + 0), ((uint8_t)22ULL));
                        gm_b16_8 t337 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t334, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t338 = gm_l8;
                        gm_tjbmaq4d1oucg t339;
                        GM_ST(uint8_t, (uint8_t *)&t339 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t339 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t339 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t339 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t339 + 0), t336);
                        GM_ST(gm_b16_8, ((uint8_t *)&t339 + 8), t337);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t339 + 24), t338);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t339);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb29:;
                {
                    uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t341 = (uint8_t)(t340 == ((uint8_t)23ULL));
                    if (!t341) {
                        goto gm_lb30;
                    }
                    {
                        gm_t88rcucg1b7uk t342 = gm_l14;
                        gm_t88rcucg1b7uk t343 = gm_l13;
                        gm_t9qkh0rsooc8d t344;
                        GM_ST(uint8_t, ((uint8_t *)&t344 + 0), ((uint8_t)23ULL));
                        gm_b16_8 t345 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t342, t343);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t346 = gm_l8;
                        gm_tjbmaq4d1oucg t347;
                        GM_ST(uint8_t, (uint8_t *)&t347 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t347 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t347 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t347 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t347 + 0), t344);
                        GM_ST(gm_b16_8, ((uint8_t *)&t347 + 8), t345);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t347 + 24), t346);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t347);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t348 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t349 = (uint8_t)(t348 == ((uint8_t)24ULL));
                    if (!t349) {
                        goto gm_lb31;
                    }
                    {
                        gm_t88rcucg1b7uk t350 = gm_l14;
                        gm_t88rcucg1b7uk t351 = gm_l14;
                        gm_t9qkh0rsooc8d t352;
                        GM_ST(uint8_t, ((uint8_t *)&t352 + 0), ((uint8_t)24ULL));
                        gm_b16_8 t353 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t350, t351);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t354 = gm_l8;
                        gm_tjbmaq4d1oucg t355;
                        GM_ST(uint8_t, (uint8_t *)&t355 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t355 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t355 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t355 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t355 + 0), t352);
                        GM_ST(gm_b16_8, ((uint8_t *)&t355 + 8), t353);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t355 + 24), t354);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t355);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb31:;
                {
                    uint8_t t356 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t357 = (uint8_t)(t356 == ((uint8_t)25ULL));
                    if (!t357) {
                        goto gm_lb32;
                    }
                    {
                        gm_t88rcucg1b7uk t358 = gm_l14;
                        gm_t88rcucg1b7uk t359 = gm_l10;
                        gm_t9qkh0rsooc8d t360;
                        GM_ST(uint8_t, ((uint8_t *)&t360 + 0), ((uint8_t)25ULL));
                        gm_b16_8 t361 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t358, t359);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t362 = gm_l8;
                        gm_tjbmaq4d1oucg t363;
                        GM_ST(uint8_t, (uint8_t *)&t363 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t363 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t363 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t363 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t363 + 0), t360);
                        GM_ST(gm_b16_8, ((uint8_t *)&t363 + 8), t361);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t363 + 24), t362);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t363);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb32:;
                {
                    uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t365 = (uint8_t)(t364 == ((uint8_t)26ULL));
                    if (!t365) {
                        goto gm_lb33;
                    }
                    {
                        gm_t88rcucg1b7uk t366 = gm_l14;
                        gm_t88rcucg1b7uk t367 = gm_l8;
                        gm_t9qkh0rsooc8d t368;
                        GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)26ULL));
                        gm_b16_8 t369 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t366, t367);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t370 = gm_l8;
                        gm_tjbmaq4d1oucg t371;
                        GM_ST(uint8_t, (uint8_t *)&t371 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t371 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t371 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t371 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t371 + 0), t368);
                        GM_ST(gm_b16_8, ((uint8_t *)&t371 + 8), t369);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t371 + 24), t370);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t371);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb33:;
                {
                    uint8_t t372 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t373 = (uint8_t)(t372 == ((uint8_t)27ULL));
                    if (!t373) {
                        goto gm_lb34;
                    }
                    {
                        gm_t88rcucg1b7uk t374 = gm_l14;
                        gm_t88rcucg1b7uk t375 = gm_l11;
                        gm_t9qkh0rsooc8d t376;
                        GM_ST(uint8_t, ((uint8_t *)&t376 + 0), ((uint8_t)27ULL));
                        gm_b16_8 t377 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t374, t375);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t378 = gm_l8;
                        gm_tjbmaq4d1oucg t379;
                        GM_ST(uint8_t, (uint8_t *)&t379 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t379 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t379 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t379 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t379 + 0), t376);
                        GM_ST(gm_b16_8, ((uint8_t *)&t379 + 8), t377);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t379 + 24), t378);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t379);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb34:;
                {
                    uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t381 = (uint8_t)(t380 == ((uint8_t)28ULL));
                    if (!t381) {
                        goto gm_lb35;
                    }
                    {
                        gm_t88rcucg1b7uk t382 = gm_l14;
                        gm_t88rcucg1b7uk t383 = gm_l11;
                        gm_t9qkh0rsooc8d t384;
                        GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)28ULL));
                        gm_b16_8 t385 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t382, t383);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t386 = gm_l8;
                        gm_tjbmaq4d1oucg t387;
                        GM_ST(uint8_t, (uint8_t *)&t387 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t387 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t387 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t387 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t387 + 0), t384);
                        GM_ST(gm_b16_8, ((uint8_t *)&t387 + 8), t385);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t387 + 24), t386);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t387);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb35:;
                {
                    uint8_t t388 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t389 = (uint8_t)(t388 == ((uint8_t)29ULL));
                    if (!t389) {
                        goto gm_lb36;
                    }
                    {
                        gm_t88rcucg1b7uk t390 = gm_l8;
                        gm_t9qkh0rsooc8d t391;
                        GM_ST(uint8_t, ((uint8_t *)&t391 + 0), ((uint8_t)29ULL));
                        gm_b16_8 t392 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t390);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t393 = gm_l8;
                        gm_tjbmaq4d1oucg t394;
                        GM_ST(uint8_t, (uint8_t *)&t394 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t394 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t394 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t394 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t394 + 0), t391);
                        GM_ST(gm_b16_8, ((uint8_t *)&t394 + 8), t392);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t394 + 24), t393);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t394);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t396 = (uint8_t)(t395 == ((uint8_t)30ULL));
                    if (!t396) {
                        goto gm_lb37;
                    }
                    {
                        gm_t88rcucg1b7uk t397 = gm_l8;
                        gm_t9qkh0rsooc8d t398;
                        GM_ST(uint8_t, ((uint8_t *)&t398 + 0), ((uint8_t)30ULL));
                        gm_b16_8 t399 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t397);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t400 = gm_l8;
                        gm_tjbmaq4d1oucg t401;
                        GM_ST(uint8_t, (uint8_t *)&t401 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t401 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t401 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t401 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t401 + 0), t398);
                        GM_ST(gm_b16_8, ((uint8_t *)&t401 + 8), t399);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t401 + 24), t400);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t401);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb37:;
                {
                    uint8_t t402 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t403 = (uint8_t)(t402 == ((uint8_t)31ULL));
                    if (!t403) {
                        goto gm_lb38;
                    }
                    {
                        gm_t88rcucg1b7uk t404 = gm_l8;
                        gm_t88rcucg1b7uk t405 = gm_l14;
                        gm_t9qkh0rsooc8d t406;
                        GM_ST(uint8_t, ((uint8_t *)&t406 + 0), ((uint8_t)31ULL));
                        gm_b16_8 t407 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t404, t405);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t408 = gm_l8;
                        gm_tjbmaq4d1oucg t409;
                        GM_ST(uint8_t, (uint8_t *)&t409 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t409 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t409 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t409 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t409 + 0), t406);
                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 8), t407);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t409 + 24), t408);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t409);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb38:;
                {
                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)32ULL));
                    if (!t411) {
                        goto gm_lb39;
                    }
                    {
                        gm_t88rcucg1b7uk t412 = gm_l8;
                        gm_t88rcucg1b7uk t413 = gm_l13;
                        gm_t9qkh0rsooc8d t414;
                        GM_ST(uint8_t, ((uint8_t *)&t414 + 0), ((uint8_t)32ULL));
                        gm_b16_8 t415 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t412, t413);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t416 = gm_l8;
                        gm_tjbmaq4d1oucg t417;
                        GM_ST(uint8_t, (uint8_t *)&t417 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t417 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t417 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t417 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 0), t414);
                        GM_ST(gm_b16_8, ((uint8_t *)&t417 + 8), t415);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t417 + 24), t416);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t417);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb39:;
                {
                    uint8_t t418 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t419 = (uint8_t)(t418 == ((uint8_t)33ULL));
                    if (!t419) {
                        goto gm_lb40;
                    }
                    {
                        gm_t88rcucg1b7uk t420 = gm_l8;
                        gm_t9qkh0rsooc8d t421;
                        GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)33ULL));
                        gm_b16_8 t422 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t420);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t423 = gm_l8;
                        gm_tjbmaq4d1oucg t424;
                        GM_ST(uint8_t, (uint8_t *)&t424 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t424 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t424 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t424 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t424 + 0), t421);
                        GM_ST(gm_b16_8, ((uint8_t *)&t424 + 8), t422);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t424 + 24), t423);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t424);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb40:;
                {
                    uint8_t t425 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t426 = (uint8_t)(t425 == ((uint8_t)34ULL));
                    if (!t426) {
                        goto gm_lb41;
                    }
                    {
                        gm_t88rcucg1b7uk t427 = gm_l8;
                        gm_t88rcucg1b7uk t428 = gm_l10;
                        gm_t9qkh0rsooc8d t429;
                        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)34ULL));
                        gm_b16_8 t430 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t427, t428);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t431 = gm_l8;
                        gm_tjbmaq4d1oucg t432;
                        GM_ST(uint8_t, (uint8_t *)&t432 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t432 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t432 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t432 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t432 + 0), t429);
                        GM_ST(gm_b16_8, ((uint8_t *)&t432 + 8), t430);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t432 + 24), t431);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t432);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb41:;
                {
                    uint8_t t433 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t434 = (uint8_t)(t433 == ((uint8_t)35ULL));
                    if (!t434) {
                        goto gm_lb42;
                    }
                    {
                        gm_t88rcucg1b7uk t435 = gm_l8;
                        gm_t88rcucg1b7uk t436 = gm_l9;
                        gm_t88rcucg1b7uk t437 = gm_l9;
                        gm_t9qkh0rsooc8d t438;
                        GM_ST(uint8_t, ((uint8_t *)&t438 + 0), ((uint8_t)35ULL));
                        gm_b16_8 t439 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t435, t436, t437);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t440 = gm_l8;
                        gm_tjbmaq4d1oucg t441;
                        GM_ST(uint8_t, (uint8_t *)&t441 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t441 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t441 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t441 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 0), t438);
                        GM_ST(gm_b16_8, ((uint8_t *)&t441 + 8), t439);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t441 + 24), t440);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t441);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb42:;
            }
            {
                {
                    uint8_t t442 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t443 = (uint8_t)(t442 == ((uint8_t)36ULL));
                    if (!t443) {
                        goto gm_lb43;
                    }
                    {
                        gm_t88rcucg1b7uk t444 = gm_l8;
                        gm_t88rcucg1b7uk t445 = gm_l13;
                        gm_t9qkh0rsooc8d t446;
                        GM_ST(uint8_t, ((uint8_t *)&t446 + 0), ((uint8_t)36ULL));
                        gm_b16_8 t447 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t444, t445);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t448 = gm_l8;
                        gm_tjbmaq4d1oucg t449;
                        GM_ST(uint8_t, (uint8_t *)&t449 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t449 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t449 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t449 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 0), t446);
                        GM_ST(gm_b16_8, ((uint8_t *)&t449 + 8), t447);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t449 + 24), t448);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t449);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb43:;
                {
                    uint8_t t450 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t451 = (uint8_t)(t450 == ((uint8_t)37ULL));
                    if (!t451) {
                        goto gm_lb44;
                    }
                    {
                        void * t452 = gm_l0;
                        gm_t88rcucg1b7uk t453 = gm_l14;
                        gm_tbngattl1fo51 t454;
                        GM_ST(uint8_t, (uint8_t *)&t454 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t454 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t454 + 0), ((uint8_t)1));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t454 + 4), t453);
                        gm_tlehlk3mrhb8h t455;
                        memset(&t455, 0, sizeof t455);
                        GM_ST(uint8_t, ((uint8_t *)&t455 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t455 + 8), t454);
                        gm_t88rcucg1b7uk t456 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t452, &t455);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l19 = t456;
                    }
                    {
                        gm_t88rcucg1b7uk t457 = gm_l19;
                        gm_t88rcucg1b7uk t458 = gm_l19;
                        gm_t88rcucg1b7uk t459 = gm_l14;
                        gm_t88rcucg1b7uk t460 = gm_l14;
                        gm_t88rcucg1b7uk t461 = gm_l10;
                        gm_t9qkh0rsooc8d t462;
                        GM_ST(uint8_t, ((uint8_t *)&t462 + 0), ((uint8_t)37ULL));
                        gm_b16_8 t463 = gm_f_tys5_4sua51g((void *)NULL, cx, NULL, t457, t458, t459, t460, t461);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t464 = gm_l8;
                        gm_tjbmaq4d1oucg t465;
                        GM_ST(uint8_t, (uint8_t *)&t465 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t465 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t465 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t465 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t465 + 0), t462);
                        GM_ST(gm_b16_8, ((uint8_t *)&t465 + 8), t463);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t465 + 24), t464);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t465);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb44:;
                {
                    uint8_t t466 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t467 = (uint8_t)(t466 == ((uint8_t)38ULL));
                    if (!t467) {
                        goto gm_lb45;
                    }
                    {
                        gm_t88rcucg1b7uk t468 = gm_l8;
                        gm_t88rcucg1b7uk t469 = gm_l14;
                        gm_t9qkh0rsooc8d t470;
                        GM_ST(uint8_t, ((uint8_t *)&t470 + 0), ((uint8_t)38ULL));
                        gm_b16_8 t471 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t468, t469);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t472 = gm_l8;
                        gm_tjbmaq4d1oucg t473;
                        GM_ST(uint8_t, (uint8_t *)&t473 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t473 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t473 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t473 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t473 + 0), t470);
                        GM_ST(gm_b16_8, ((uint8_t *)&t473 + 8), t471);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t473 + 24), t472);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t473);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb45:;
                {
                    uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t475 = (uint8_t)(t474 == ((uint8_t)39ULL));
                    if (!t475) {
                        goto gm_lb46;
                    }
                    {
                        gm_t88rcucg1b7uk t476 = gm_l8;
                        gm_t9qkh0rsooc8d t477;
                        GM_ST(uint8_t, ((uint8_t *)&t477 + 0), ((uint8_t)39ULL));
                        gm_b16_8 t478 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t476);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t479 = gm_l8;
                        gm_tjbmaq4d1oucg t480;
                        GM_ST(uint8_t, (uint8_t *)&t480 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t480 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t480 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t480 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t480 + 0), t477);
                        GM_ST(gm_b16_8, ((uint8_t *)&t480 + 8), t478);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t480 + 24), t479);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t480);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb46:;
                {
                    uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t482 = (uint8_t)(t481 == ((uint8_t)40ULL));
                    if (!t482) {
                        goto gm_lb47;
                    }
                    {
                        gm_t88rcucg1b7uk t483 = gm_l8;
                        gm_t88rcucg1b7uk t484 = gm_l13;
                        gm_t9qkh0rsooc8d t485;
                        GM_ST(uint8_t, ((uint8_t *)&t485 + 0), ((uint8_t)40ULL));
                        gm_b16_8 t486 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t483, t484);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t487 = gm_l8;
                        gm_tjbmaq4d1oucg t488;
                        GM_ST(uint8_t, (uint8_t *)&t488 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t488 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t488 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t488 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t488 + 0), t485);
                        GM_ST(gm_b16_8, ((uint8_t *)&t488 + 8), t486);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t488 + 24), t487);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t488);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb47:;
            }
            {
                {
                    uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t490 = (uint8_t)(t489 == ((uint8_t)41ULL));
                    if (!t490) {
                        goto gm_lb48;
                    }
                    {
                        gm_t88rcucg1b7uk t491 = gm_l8;
                        gm_t9qkh0rsooc8d t492;
                        GM_ST(uint8_t, ((uint8_t *)&t492 + 0), ((uint8_t)41ULL));
                        gm_b16_8 t493 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t491);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t494 = gm_l8;
                        gm_tjbmaq4d1oucg t495;
                        GM_ST(uint8_t, (uint8_t *)&t495 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t495 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t495 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t495 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t495 + 0), t492);
                        GM_ST(gm_b16_8, ((uint8_t *)&t495 + 8), t493);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t495 + 24), t494);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t495);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb48:;
                {
                    uint8_t t496 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t497 = (uint8_t)(t496 == ((uint8_t)42ULL));
                    if (!t497) {
                        goto gm_lb49;
                    }
                    {
                        gm_t88rcucg1b7uk t498 = gm_l8;
                        gm_t9qkh0rsooc8d t499;
                        GM_ST(uint8_t, ((uint8_t *)&t499 + 0), ((uint8_t)42ULL));
                        gm_b16_8 t500 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t498);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t501 = gm_l8;
                        gm_tjbmaq4d1oucg t502;
                        GM_ST(uint8_t, (uint8_t *)&t502 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t502 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t502 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t502 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t502 + 0), t499);
                        GM_ST(gm_b16_8, ((uint8_t *)&t502 + 8), t500);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t502 + 24), t501);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t502);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb49:;
                {
                    uint8_t t503 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t504 = (uint8_t)(t503 == ((uint8_t)43ULL));
                    if (!t504) {
                        goto gm_lb50;
                    }
                    {
                        gm_t88rcucg1b7uk t505 = gm_l8;
                        gm_t9qkh0rsooc8d t506;
                        GM_ST(uint8_t, ((uint8_t *)&t506 + 0), ((uint8_t)43ULL));
                        gm_b16_8 t507 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t505);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t508 = gm_l8;
                        gm_tjbmaq4d1oucg t509;
                        GM_ST(uint8_t, (uint8_t *)&t509 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t509 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t509 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t509 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t509 + 0), t506);
                        GM_ST(gm_b16_8, ((uint8_t *)&t509 + 8), t507);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t509 + 24), t508);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t509);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb50:;
                {
                    uint8_t t510 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t511 = (uint8_t)(t510 == ((uint8_t)44ULL));
                    if (!t511) {
                        goto gm_lb51;
                    }
                    {
                        gm_b16_8 t512 = gm_l18;
                        void * t513 = gm_l0;
                        gm_t88rcucg1b7uk t514 = gm_l14;
                        gm_tbngattl1fo51 t515;
                        GM_ST(uint8_t, (uint8_t *)&t515 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t515 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t515 + 0), ((uint8_t)1));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t515 + 4), t514);
                        gm_t9qkh0rsooc8d t516;
                        GM_ST(uint8_t, ((uint8_t *)&t516 + 0), ((uint8_t)44ULL));
                        gm_tlehlk3mrhb8h t517;
                        memset(&t517, 0, sizeof t517);
                        GM_ST(uint8_t, ((uint8_t *)&t517 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t517 + 8), t515);
                        gm_t88rcucg1b7uk t518 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t513, &t517);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tjbmaq4d1oucg t519;
                        GM_ST(uint8_t, (uint8_t *)&t519 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t519 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t519 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t519 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 0), t516);
                        GM_ST(gm_b16_8, ((uint8_t *)&t519 + 8), t512);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t519 + 24), t518);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t519);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb51:;
                {
                    uint8_t t520 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t521 = (uint8_t)(t520 == ((uint8_t)45ULL));
                    if (!t521) {
                        goto gm_lb52;
                    }
                    {
                        gm_t88rcucg1b7uk t522 = gm_l14;
                        gm_t9qkh0rsooc8d t523;
                        GM_ST(uint8_t, ((uint8_t *)&t523 + 0), ((uint8_t)45ULL));
                        gm_b16_8 t524 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t522);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t525 = gm_l0;
                        gm_t88rcucg1b7uk t526 = gm_l14;
                        gm_t88rcucg1b7uk t527 = gm_f_optional_rh6okj3((void *)NULL, cx, NULL, t525, t526);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tjbmaq4d1oucg t528;
                        GM_ST(uint8_t, (uint8_t *)&t528 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t528 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t528 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t528 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t528 + 0), t523);
                        GM_ST(gm_b16_8, ((uint8_t *)&t528 + 8), t524);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t528 + 24), t527);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t528);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb52:;
                {
                    uint8_t t529 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t530 = (uint8_t)(t529 == ((uint8_t)46ULL));
                    if (!t530) {
                        goto gm_lb53;
                    }
                    {
                        gm_t88rcucg1b7uk t531 = gm_l12;
                        gm_t9qkh0rsooc8d t532;
                        GM_ST(uint8_t, ((uint8_t *)&t532 + 0), ((uint8_t)46ULL));
                        gm_b16_8 t533 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t531);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t534 = gm_l16;
                        gm_tjbmaq4d1oucg t535;
                        GM_ST(uint8_t, (uint8_t *)&t535 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t535 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t535 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t535 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t535 + 0), t532);
                        GM_ST(gm_b16_8, ((uint8_t *)&t535 + 8), t533);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t535 + 24), t534);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t535);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t536 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t537 = (uint8_t)(t536 == ((uint8_t)47ULL));
                    if (!t537) {
                        goto gm_lb54;
                    }
                    {
                        gm_t88rcucg1b7uk t538 = gm_l15;
                        gm_t88rcucg1b7uk t539 = gm_l15;
                        gm_t9qkh0rsooc8d t540;
                        GM_ST(uint8_t, ((uint8_t *)&t540 + 0), ((uint8_t)47ULL));
                        gm_b16_8 t541 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t538, t539);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t542 = gm_l8;
                        gm_tjbmaq4d1oucg t543;
                        GM_ST(uint8_t, (uint8_t *)&t543 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t543 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t543 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t543 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t543 + 0), t540);
                        GM_ST(gm_b16_8, ((uint8_t *)&t543 + 8), t541);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t543 + 24), t542);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t543);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb54:;
                {
                    uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t545 = (uint8_t)(t544 == ((uint8_t)48ULL));
                    if (!t545) {
                        goto gm_lb55;
                    }
                    {
                        gm_t88rcucg1b7uk t546 = gm_l8;
                        gm_t9qkh0rsooc8d t547;
                        GM_ST(uint8_t, ((uint8_t *)&t547 + 0), ((uint8_t)48ULL));
                        gm_b16_8 t548 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t546);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t549 = gm_l8;
                        gm_tjbmaq4d1oucg t550;
                        GM_ST(uint8_t, (uint8_t *)&t550 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t550 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t550 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t550 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t550 + 0), t547);
                        GM_ST(gm_b16_8, ((uint8_t *)&t550 + 8), t548);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t550 + 24), t549);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t550);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb55:;
                {
                    uint8_t t551 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t552 = (uint8_t)(t551 == ((uint8_t)49ULL));
                    if (!t552) {
                        goto gm_lb56;
                    }
                    {
                        gm_t88rcucg1b7uk t553 = gm_l8;
                        gm_t9qkh0rsooc8d t554;
                        GM_ST(uint8_t, ((uint8_t *)&t554 + 0), ((uint8_t)49ULL));
                        gm_b16_8 t555 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t553);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t556 = gm_l8;
                        gm_tjbmaq4d1oucg t557;
                        GM_ST(uint8_t, (uint8_t *)&t557 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t557 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t557 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t557 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t557 + 0), t554);
                        GM_ST(gm_b16_8, ((uint8_t *)&t557 + 8), t555);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t557 + 24), t556);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t557);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb56:;
                {
                    uint8_t t558 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t559 = (uint8_t)(t558 == ((uint8_t)50ULL));
                    if (!t559) {
                        goto gm_lb57;
                    }
                    {
                        gm_b16_8 t560 = gm_l18;
                        gm_t88rcucg1b7uk t561 = gm_l16;
                        gm_t9qkh0rsooc8d t562;
                        GM_ST(uint8_t, ((uint8_t *)&t562 + 0), ((uint8_t)50ULL));
                        gm_tjbmaq4d1oucg t563;
                        GM_ST(uint8_t, (uint8_t *)&t563 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t563 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t563 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t563 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t563 + 0), t562);
                        GM_ST(gm_b16_8, ((uint8_t *)&t563 + 8), t560);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t563 + 24), t561);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t563);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb57:;
                {
                    uint8_t t564 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t565 = (uint8_t)(t564 == ((uint8_t)51ULL));
                    if (!t565) {
                        goto gm_lb58;
                    }
                    {
                        void * t566 = gm_l0;
                        gm_t88rcucg1b7uk t567 = gm_l10;
                        gm_t9qkh0rsooc8d t568;
                        GM_ST(uint8_t, ((uint8_t *)&t568 + 0), ((uint8_t)51ULL));
                        gm_t88rcucg1b7uk t569 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t566, ((uint8_t)0), t567);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t570 = gm_l10;
                        gm_t88rcucg1b7uk t571 = gm_l8;
                        gm_b16_8 t572 = gm_f_tys3_rfsl91n((void *)NULL, cx, NULL, t569, t570, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t573 = gm_l8;
                        gm_tjbmaq4d1oucg t574;
                        GM_ST(uint8_t, (uint8_t *)&t574 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t574 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t574 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t574 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t574 + 0), t568);
                        GM_ST(gm_b16_8, ((uint8_t *)&t574 + 8), t572);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t574 + 24), t573);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t574);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb58:;
                {
                    uint8_t t575 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t576 = (uint8_t)(t575 == ((uint8_t)52ULL));
                    if (!t576) {
                        goto gm_lb59;
                    }
                    {
                        void * t577 = gm_l0;
                        gm_t88rcucg1b7uk t578 = gm_l10;
                        gm_t9qkh0rsooc8d t579;
                        GM_ST(uint8_t, ((uint8_t *)&t579 + 0), ((uint8_t)52ULL));
                        gm_t88rcucg1b7uk t580 = gm_f_ptr_t1h2m2d((void *)NULL, cx, NULL, t577, ((uint8_t)0), t578);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t581 = gm_l10;
                        gm_b16_8 t582 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t580, t581);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t583 = gm_l8;
                        gm_tjbmaq4d1oucg t584;
                        GM_ST(uint8_t, (uint8_t *)&t584 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t584 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t584 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t584 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t584 + 0), t579);
                        GM_ST(gm_b16_8, ((uint8_t *)&t584 + 8), t582);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t584 + 24), t583);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t584);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb59:;
            }
            {
                {
                    uint8_t t585 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t586 = (uint8_t)(t585 == ((uint8_t)53ULL));
                    if (!t586) {
                        goto gm_lb60;
                    }
                    {
                        gm_b16_8 t587 = gm_l18;
                        gm_t88rcucg1b7uk t588 = gm_l10;
                        gm_t9qkh0rsooc8d t589;
                        GM_ST(uint8_t, ((uint8_t *)&t589 + 0), ((uint8_t)53ULL));
                        gm_tjbmaq4d1oucg t590;
                        GM_ST(uint8_t, (uint8_t *)&t590 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t590 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t590 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t590 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t590 + 0), t589);
                        GM_ST(gm_b16_8, ((uint8_t *)&t590 + 8), t587);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t590 + 24), t588);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t590);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb60:;
                {
                    uint8_t t591 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t592 = (uint8_t)(t591 == ((uint8_t)54ULL));
                    if (!t592) {
                        goto gm_lb61;
                    }
                    {
                        void * t593 = gm_l0;
                        gm_t9qkh0rsooc8d t594;
                        GM_ST(uint8_t, ((uint8_t *)&t594 + 0), ((uint8_t)54ULL));
                        gm_t88rcucg1b7uk t595 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t593, ((uint8_t)1), ((uint16_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t596 = gm_l14;
                        gm_b16_8 t597 = gm_f_tys2_lee81cn((void *)NULL, cx, NULL, t595, t596);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t598 = gm_l16;
                        gm_tjbmaq4d1oucg t599;
                        GM_ST(uint8_t, (uint8_t *)&t599 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t599 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t599 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t599 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t599 + 0), t594);
                        GM_ST(gm_b16_8, ((uint8_t *)&t599 + 8), t597);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t599 + 24), t598);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t599);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb61:;
                {
                    uint8_t t600 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t601 = (uint8_t)(t600 == ((uint8_t)55ULL));
                    if (!t601) {
                        goto gm_lb62;
                    }
                    {
                        void * t602 = gm_l0;
                        gm_t9qkh0rsooc8d t603;
                        GM_ST(uint8_t, ((uint8_t *)&t603 + 0), ((uint8_t)55ULL));
                        gm_t88rcucg1b7uk t604 = gm_f_int_ci6airg((void *)NULL, cx, NULL, t602, ((uint8_t)1), ((uint16_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t605 = gm_f_tys1_iubdpsh((void *)NULL, cx, NULL, t604);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t606 = gm_l8;
                        gm_tjbmaq4d1oucg t607;
                        GM_ST(uint8_t, (uint8_t *)&t607 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t607 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t607 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t607 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t607 + 0), t603);
                        GM_ST(gm_b16_8, ((uint8_t *)&t607 + 8), t605);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t607 + 24), t606);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t607);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb62:;
                gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 59, 5);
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
__attribute__((aligned(4))) void gm_f_sys_sig_281pr5s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_sys_sig_281pr5s F;
    void * gm_l0; /* tys */
    gm_b16_8 gm_l1; /* name */
    gm_taari1s0m51a7 gm_l2; /* found */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t9qkh0rsooc8d gm_l6; /* op */
    gm_t9qkh0rsooc8d gm_l7; /* op */
    gm_t88rcucg1b7uk gm_l8; /* i64_ty */
    gm_t88rcucg1b7uk gm_l9; /* u64_ty */
    gm_t88rcucg1b7uk gm_l10; /* u32_ty */
    gm_t88rcucg1b7uk gm_l11; /* u16_ty */
    gm_t88rcucg1b7uk gm_l12; /* u8_ty */
    gm_t88rcucg1b7uk gm_l13; /* buf */
    gm_t88rcucg1b7uk gm_l14; /* string_ty */
    gm_t88rcucg1b7uk gm_l15; /* raw */
    gm_t88rcucg1b7uk gm_l16; /* unit */
    gm_t88rcucg1b7uk gm_l17; /* stat_buf */
    gm_b16_8 gm_l18; /* none */
    gm_t88rcucg1b7uk gm_l19; /* strs */
    GM_STACK_CHECK(&F, 4351u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t33n0l69h606q gm_l20;
    {
        gm_taari1s0m51a7 t64;
        memset(&t64, 0, sizeof t64);
        gm_l2 = t64;
        gm_t9qkh0rsooc8d t65;
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
        gm_t9qkh0rsooc8d t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)1ULL));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)2ULL));
        gm_t9qkh0rsooc8d t68;
        GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t69;
        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)4ULL));
        gm_t9qkh0rsooc8d t70;
        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)5ULL));
        gm_t9qkh0rsooc8d t71;
        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)6ULL));
        gm_t9qkh0rsooc8d t72;
        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)7ULL));
        gm_t9qkh0rsooc8d t73;
        GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)8ULL));
        gm_t9qkh0rsooc8d t74;
        GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)9ULL));
        gm_t9qkh0rsooc8d t75;
        GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)10ULL));
        gm_t9qkh0rsooc8d t76;
        GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)11ULL));
        gm_t9qkh0rsooc8d t77;
        GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)12ULL));
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)13ULL));
        gm_t9qkh0rsooc8d t79;
        GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)14ULL));
        gm_t9qkh0rsooc8d t80;
        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)15ULL));
        gm_t9qkh0rsooc8d t81;
        GM_ST(uint8_t, ((uint8_t *)&t81 + 0), ((uint8_t)16ULL));
        gm_t9qkh0rsooc8d t82;
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)17ULL));
        gm_t9qkh0rsooc8d t83;
        GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)18ULL));
        gm_t9qkh0rsooc8d t84;
        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)19ULL));
        gm_t9qkh0rsooc8d t85;
        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)20ULL));
        gm_t9qkh0rsooc8d t86;
        GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)21ULL));
        gm_t9qkh0rsooc8d t87;
        GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)22ULL));
        gm_t9qkh0rsooc8d t88;
        GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)23ULL));
        gm_t9qkh0rsooc8d t89;
        GM_ST(uint8_t, ((uint8_t *)&t89 + 0), ((uint8_t)24ULL));
        gm_t9qkh0rsooc8d t90;
        GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)25ULL));
        gm_t9qkh0rsooc8d t91;
        GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)26ULL));
        gm_t9qkh0rsooc8d t92;
        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)27ULL));
        gm_t9qkh0rsooc8d t93;
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)28ULL));
        gm_t9qkh0rsooc8d t94;
        GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)29ULL));
        gm_t9qkh0rsooc8d t95;
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)30ULL));
        gm_t9qkh0rsooc8d t96;
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)31ULL));
        gm_t9qkh0rsooc8d t97;
        GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)32ULL));
        gm_t9qkh0rsooc8d t98;
        GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)33ULL));
        gm_t9qkh0rsooc8d t99;
        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)34ULL));
        gm_t9qkh0rsooc8d t100;
        GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)35ULL));
        gm_t9qkh0rsooc8d t101;
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)36ULL));
        gm_t9qkh0rsooc8d t102;
        GM_ST(uint8_t, ((uint8_t *)&t102 + 0), ((uint8_t)37ULL));
        gm_t9qkh0rsooc8d t103;
        GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)38ULL));
        gm_t9qkh0rsooc8d t104;
        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)39ULL));
        gm_t9qkh0rsooc8d t105;
        GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)40ULL));
        gm_t9qkh0rsooc8d t106;
        GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)41ULL));
        gm_t9qkh0rsooc8d t107;
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)42ULL));
        gm_t9qkh0rsooc8d t108;
        GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)43ULL));
        gm_t9qkh0rsooc8d t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)44ULL));
        gm_t9qkh0rsooc8d t110;
        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)45ULL));
        gm_t9qkh0rsooc8d t111;
        GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)46ULL));
        gm_t9qkh0rsooc8d t112;
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)47ULL));
        gm_t9qkh0rsooc8d t113;
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)48ULL));
        gm_t9qkh0rsooc8d t114;
        GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)49ULL));
        gm_t9qkh0rsooc8d t115;
        GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)50ULL));
        gm_t9qkh0rsooc8d t116;
        GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)51ULL));
        gm_t9qkh0rsooc8d t117;
        GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)52ULL));
        gm_t9qkh0rsooc8d t118;
        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)53ULL));
        gm_t9qkh0rsooc8d t119;
        GM_ST(uint8_t, ((uint8_t *)&t119 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t120;
        GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)55ULL));
        gm_t5kdmrivid97p t121;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 0), t65);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 1), t66);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 2), t67);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 3), t68);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 4), t69);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 5), t70);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 6), t71);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 7), t72);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 8), t73);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 9), t74);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 10), t75);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 11), t76);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 12), t77);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 13), t78);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 14), t79);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 15), t80);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 16), t81);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 17), t82);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 18), t83);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 19), t84);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 20), t85);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 21), t86);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 22), t87);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 23), t88);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 24), t89);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 25), t90);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 26), t91);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 27), t92);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 28), t93);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 29), t94);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 30), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 31), t96);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 32), t97);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 33), t98);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 34), t99);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 35), t100);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 36), t101);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 37), t102);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 38), t103);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 39), t104);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 40), t105);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 41), t106);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 42), t107);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 43), t108);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 44), t109);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 45), t110);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 46), t111);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 47), t112);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 48), t113);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 49), t114);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 50), t115);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 51), t116);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 52), t117);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 53), t118);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 54), t119);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t121 + 55), t120);
        F.l3 = t121;
        void * t122 = (void *)((uint8_t *)&F.l3);
        uint64_t t123 = ((uintptr_t)((uint64_t)56ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t124;
        GM_ST(void *, (uint8_t *)&t124, (void *)(((uint8_t *)t122 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t124 + 8, (uintptr_t)(t123));
        gm_l4 = t124;
        gm_l5 = ((uint64_t)0ULL);
    }
    {
        {
            for (;;) {
                uint64_t t125 = gm_l5;
                uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t127 = (t125 < t126);
                if (!t127) {
                    goto gm_lb1;
                }
                {
                    void * t128 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint64_t t130 = gm_l5;
                    {
                        {
                            gm_t9qkh0rsooc8d t131 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t128) + (uintptr_t)t130 * 1));
                            gm_l6 = t131;
                            gm_t9qkh0rsooc8d t132 = gm_l6;
                            gm_b16_8 t133 = gm_f_sys_name_pcdoujk(t132);
                            gm_b16_8 t134 = gm_l1;
                            uint8_t t135 = (gm_eq0iqiubfm7e(((uint8_t *)&t133), ((uint8_t *)&t134)));
                            if (t135) {
                                gm_t9qkh0rsooc8d t136 = gm_l6;
                                gm_taari1s0m51a7 t137;
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t137), t136);
                                ((uint8_t *)&t137)[1] = 1;
                                gm_l2 = t137;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 44, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t138 = gm_l5;
                uint64_t t139 = (uint64_t)((uint64_t)t138 + (uint64_t)((uint64_t)1ULL));
                gm_l5 = t139;
            }
        }
gm_lb1:;
        uint8_t t140 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
        if (t140) {
            gm_t9qkh0rsooc8d t141 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l2));
            gm_l7 = t141;
        } else {
            memset(&(*(gm_t33n0l69h606q *)gm_out), 0, sizeof (*(gm_t33n0l69h606q *)gm_out));
            goto gm_fdone;
        }
        void * t142 = gm_l0;
        gm_t88rcucg1b7uk t143 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t142, ((uint8_t)1), ((uint16_t)64ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t143;
        void * t144 = gm_l0;
        gm_t88rcucg1b7uk t145 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t144, ((uint8_t)0), ((uint16_t)64ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t145;
        void * t146 = gm_l0;
        gm_t88rcucg1b7uk t147 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t146, ((uint8_t)0), ((uint16_t)32ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t147;
        void * t148 = gm_l0;
        gm_t88rcucg1b7uk t149 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t148, ((uint8_t)0), ((uint16_t)16ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t149;
        void * t150 = gm_l0;
        gm_t88rcucg1b7uk t151 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t150, ((uint8_t)0), ((uint16_t)8ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l12 = t151;
        void * t152 = gm_l0;
        gm_t88rcucg1b7uk t153 = gm_l12;
        gm_tbngattl1fo51 t154;
        GM_ST(uint8_t, (uint8_t *)&t154 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t154 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t154 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t154 + 4), t153);
        gm_tlehlk3mrhb8h t155;
        memset(&t155, 0, sizeof t155);
        GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)10ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t155 + 8), t154);
        gm_t88rcucg1b7uk t156 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t152, &t155);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t156;
        void * t157 = gm_l0;
        gm_t88rcucg1b7uk t158 = gm_f_string_ty_j74ff0o_sso7d0d((void *)NULL, cx, NULL, t157);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l14 = t158;
        void * t159 = gm_l0;
        gm_tlehlk3mrhb8h t160;
        memset(&t160, 0, sizeof t160);
        GM_ST(uint8_t, ((uint8_t *)&t160 + 0), ((uint8_t)7ULL));
        gm_t88rcucg1b7uk t161 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t159, &t160);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t161;
        void * t162 = gm_l0;
        gm_t88rcucg1b7uk t163 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t162);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t163;
    }
    {
        void * t164 = gm_l0;
        gm_t88rcucg1b7uk t165 = gm_l8;
        gm_tbngattl1fo51 t166;
        GM_ST(uint8_t, (uint8_t *)&t166 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t166 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t166 + 0), ((uint8_t)0));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t166 + 4), t165);
        gm_tlehlk3mrhb8h t167;
        memset(&t167, 0, sizeof t167);
        GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)10ULL));
        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t167 + 8), t166);
        gm_t88rcucg1b7uk t168 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t164, &t167);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t168;
        gm_b16_8 t169 = gm_f_empty_slice_rcd2jln();
        gm_l18 = t169;
        {
            {
                {
                    uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t171 = (uint8_t)(t170 == ((uint8_t)0ULL));
                    if (!t171) {
                        goto gm_lb7;
                    }
                    {
                        gm_t88rcucg1b7uk t172 = gm_l13;
                        gm_t9qkh0rsooc8d t173;
                        GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)0ULL));
                        gm_b16_8 t174 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t172);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t175 = gm_l8;
                        gm_tjbmaq4d1oucg t176;
                        GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t176 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t176 + 0), t173);
                        GM_ST(gm_b16_8, ((uint8_t *)&t176 + 8), t174);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t176 + 24), t175);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t176);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)1ULL));
                    if (!t178) {
                        goto gm_lb8;
                    }
                    {
                        gm_b16_8 t179 = gm_l18;
                        gm_t88rcucg1b7uk t180 = gm_l9;
                        gm_t9qkh0rsooc8d t181;
                        GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)1ULL));
                        gm_tjbmaq4d1oucg t182;
                        GM_ST(uint8_t, (uint8_t *)&t182 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t182 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t182 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t182 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t182 + 0), t181);
                        GM_ST(gm_b16_8, ((uint8_t *)&t182 + 8), t179);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t182 + 24), t180);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t182);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t184 = (uint8_t)(t183 == ((uint8_t)2ULL));
                    if (!t184) {
                        goto gm_lb9;
                    }
                    {
                        gm_b16_8 t185 = gm_l18;
                        gm_t88rcucg1b7uk t186 = gm_l8;
                        gm_t9qkh0rsooc8d t187;
                        GM_ST(uint8_t, ((uint8_t *)&t187 + 0), ((uint8_t)2ULL));
                        gm_tjbmaq4d1oucg t188;
                        GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t188 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t188 + 0), t187);
                        GM_ST(gm_b16_8, ((uint8_t *)&t188 + 8), t185);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t188 + 24), t186);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t188);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb9:;
                {
                    uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t190 = (uint8_t)(t189 == ((uint8_t)3ULL));
                    if (!t190) {
                        goto gm_lb10;
                    }
                    {
                        gm_t88rcucg1b7uk t191 = gm_l9;
                        gm_t9qkh0rsooc8d t192;
                        GM_ST(uint8_t, ((uint8_t *)&t192 + 0), ((uint8_t)3ULL));
                        gm_b16_8 t193 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t191);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t194 = gm_l16;
                        gm_tjbmaq4d1oucg t195;
                        GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t195 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t195 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t195 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t195 + 0), t192);
                        GM_ST(gm_b16_8, ((uint8_t *)&t195 + 8), t193);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t195 + 24), t194);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t195);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb10:;
                {
                    uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t197 = (uint8_t)(t196 == ((uint8_t)4ULL));
                    if (!t197) {
                        goto gm_lb11;
                    }
                    {
                        gm_t88rcucg1b7uk t198 = gm_l13;
                        gm_t9qkh0rsooc8d t199;
                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)4ULL));
                        gm_b16_8 t200 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t201 = gm_l16;
                        gm_tjbmaq4d1oucg t202;
                        GM_ST(uint8_t, (uint8_t *)&t202 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t202 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t202 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t202 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t202 + 0), t199);
                        GM_ST(gm_b16_8, ((uint8_t *)&t202 + 8), t200);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t202 + 24), t201);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t202);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb11:;
                {
                    uint8_t t203 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t204 = (uint8_t)(t203 == ((uint8_t)5ULL));
                    if (!t204) {
                        goto gm_lb12;
                    }
                    {
                        gm_t88rcucg1b7uk t205 = gm_l14;
                        gm_t88rcucg1b7uk t206 = gm_l10;
                        gm_t9qkh0rsooc8d t207;
                        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)5ULL));
                        gm_b16_8 t208 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t205, t206);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t209 = gm_l8;
                        gm_tjbmaq4d1oucg t210;
                        GM_ST(uint8_t, (uint8_t *)&t210 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t210 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t210 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t210 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t210 + 0), t207);
                        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 8), t208);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t210 + 24), t209);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t210);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t212 = (uint8_t)(t211 == ((uint8_t)6ULL));
                    if (!t212) {
                        goto gm_lb13;
                    }
                    {
                        gm_t88rcucg1b7uk t213 = gm_l8;
                        gm_t9qkh0rsooc8d t214;
                        GM_ST(uint8_t, ((uint8_t *)&t214 + 0), ((uint8_t)6ULL));
                        gm_b16_8 t215 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t213);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t216 = gm_l8;
                        gm_tjbmaq4d1oucg t217;
                        GM_ST(uint8_t, (uint8_t *)&t217 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t217 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t217 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t217 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t217 + 0), t214);
                        GM_ST(gm_b16_8, ((uint8_t *)&t217 + 8), t215);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t217 + 24), t216);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t217);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb13:;
                {
                    uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)7ULL));
                    if (!t219) {
                        goto gm_lb14;
                    }
                    {
                        gm_t88rcucg1b7uk t220 = gm_l8;
                        gm_t88rcucg1b7uk t221 = gm_l13;
                        gm_t9qkh0rsooc8d t222;
                        GM_ST(uint8_t, ((uint8_t *)&t222 + 0), ((uint8_t)7ULL));
                        gm_b16_8 t223 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t220, t221);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t224 = gm_l8;
                        gm_tjbmaq4d1oucg t225;
                        GM_ST(uint8_t, (uint8_t *)&t225 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t225 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t225 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t225 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t225 + 0), t222);
                        GM_ST(gm_b16_8, ((uint8_t *)&t225 + 8), t223);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t225 + 24), t224);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t225);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb14:;
                {
                    uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t227 = (uint8_t)(t226 == ((uint8_t)8ULL));
                    if (!t227) {
                        goto gm_lb15;
                    }
                    {
                        gm_t88rcucg1b7uk t228 = gm_l8;
                        gm_t88rcucg1b7uk t229 = gm_l14;
                        gm_t9qkh0rsooc8d t230;
                        GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)8ULL));
                        gm_b16_8 t231 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t228, t229);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t232 = gm_l8;
                        gm_tjbmaq4d1oucg t233;
                        GM_ST(uint8_t, (uint8_t *)&t233 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t233 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t233 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t233 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t233 + 0), t230);
                        GM_ST(gm_b16_8, ((uint8_t *)&t233 + 8), t231);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t233 + 24), t232);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t233);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb15:;
                {
                    uint8_t t234 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t235 = (uint8_t)(t234 == ((uint8_t)9ULL));
                    if (!t235) {
                        goto gm_lb16;
                    }
                    {
                        gm_t88rcucg1b7uk t236 = gm_l8;
                        gm_t88rcucg1b7uk t237 = gm_l8;
                        gm_t88rcucg1b7uk t238 = gm_l10;
                        gm_t9qkh0rsooc8d t239;
                        GM_ST(uint8_t, ((uint8_t *)&t239 + 0), ((uint8_t)9ULL));
                        gm_b16_8 t240 = gm_f_tys3_rfsl91n_sso7d0d((void *)NULL, cx, NULL, t236, t237, t238);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t241 = gm_l8;
                        gm_tjbmaq4d1oucg t242;
                        GM_ST(uint8_t, (uint8_t *)&t242 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t242 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t242 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t242 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t242 + 0), t239);
                        GM_ST(gm_b16_8, ((uint8_t *)&t242 + 8), t240);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t242 + 24), t241);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t242);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb16:;
                {
                    uint8_t t243 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t244 = (uint8_t)(t243 == ((uint8_t)10ULL));
                    if (!t244) {
                        goto gm_lb17;
                    }
                    {
                        gm_t88rcucg1b7uk t245 = gm_l14;
                        gm_t88rcucg1b7uk t246 = gm_l17;
                        gm_t9qkh0rsooc8d t247;
                        GM_ST(uint8_t, ((uint8_t *)&t247 + 0), ((uint8_t)10ULL));
                        gm_b16_8 t248 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t245, t246);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t249 = gm_l8;
                        gm_tjbmaq4d1oucg t250;
                        GM_ST(uint8_t, (uint8_t *)&t250 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t250 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t250 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t250 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t250 + 0), t247);
                        GM_ST(gm_b16_8, ((uint8_t *)&t250 + 8), t248);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t250 + 24), t249);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t250);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb17:;
                {
                    uint8_t t251 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t252 = (uint8_t)(t251 == ((uint8_t)11ULL));
                    if (!t252) {
                        goto gm_lb18;
                    }
                    {
                        gm_t88rcucg1b7uk t253 = gm_l14;
                        gm_t9qkh0rsooc8d t254;
                        GM_ST(uint8_t, ((uint8_t *)&t254 + 0), ((uint8_t)11ULL));
                        gm_b16_8 t255 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t253);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t256 = gm_l8;
                        gm_tjbmaq4d1oucg t257;
                        GM_ST(uint8_t, (uint8_t *)&t257 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t257 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t257 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t257 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t257 + 0), t254);
                        GM_ST(gm_b16_8, ((uint8_t *)&t257 + 8), t255);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t257 + 24), t256);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t257);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t258 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t259 = (uint8_t)(t258 == ((uint8_t)12ULL));
                    if (!t259) {
                        goto gm_lb19;
                    }
                    {
                        gm_t88rcucg1b7uk t260 = gm_l14;
                        gm_t88rcucg1b7uk t261 = gm_l14;
                        gm_t9qkh0rsooc8d t262;
                        GM_ST(uint8_t, ((uint8_t *)&t262 + 0), ((uint8_t)12ULL));
                        gm_b16_8 t263 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t260, t261);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t264 = gm_l8;
                        gm_tjbmaq4d1oucg t265;
                        GM_ST(uint8_t, (uint8_t *)&t265 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t265 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t265 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t265 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t265 + 0), t262);
                        GM_ST(gm_b16_8, ((uint8_t *)&t265 + 8), t263);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t265 + 24), t264);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t265);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb19:;
                {
                    uint8_t t266 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t267 = (uint8_t)(t266 == ((uint8_t)13ULL));
                    if (!t267) {
                        goto gm_lb20;
                    }
                    {
                        gm_t88rcucg1b7uk t268 = gm_l14;
                        gm_t9qkh0rsooc8d t269;
                        GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)13ULL));
                        gm_b16_8 t270 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t268);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t271 = gm_l8;
                        gm_tjbmaq4d1oucg t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t272 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t272 + 0), t269);
                        GM_ST(gm_b16_8, ((uint8_t *)&t272 + 8), t270);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t272 + 24), t271);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t272);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb20:;
                {
                    uint8_t t273 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)14ULL));
                    if (!t274) {
                        goto gm_lb21;
                    }
                    {
                        gm_t88rcucg1b7uk t275 = gm_l14;
                        gm_t9qkh0rsooc8d t276;
                        GM_ST(uint8_t, ((uint8_t *)&t276 + 0), ((uint8_t)14ULL));
                        gm_b16_8 t277 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t275);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t278 = gm_l8;
                        gm_tjbmaq4d1oucg t279;
                        GM_ST(uint8_t, (uint8_t *)&t279 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t279 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t279 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t279 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t279 + 0), t276);
                        GM_ST(gm_b16_8, ((uint8_t *)&t279 + 8), t277);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t279 + 24), t278);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t279);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb21:;
                {
                    uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t281 = (uint8_t)(t280 == ((uint8_t)15ULL));
                    if (!t281) {
                        goto gm_lb22;
                    }
                    {
                        gm_t88rcucg1b7uk t282 = gm_l14;
                        gm_t9qkh0rsooc8d t283;
                        GM_ST(uint8_t, ((uint8_t *)&t283 + 0), ((uint8_t)15ULL));
                        gm_b16_8 t284 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t282);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t285 = gm_l8;
                        gm_tjbmaq4d1oucg t286;
                        GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t286 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t286 + 0), t283);
                        GM_ST(gm_b16_8, ((uint8_t *)&t286 + 8), t284);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t286 + 24), t285);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t286);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb22:;
                {
                    uint8_t t287 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t288 = (uint8_t)(t287 == ((uint8_t)16ULL));
                    if (!t288) {
                        goto gm_lb23;
                    }
                    {
                        gm_t88rcucg1b7uk t289 = gm_l8;
                        gm_t88rcucg1b7uk t290 = gm_l13;
                        gm_t9qkh0rsooc8d t291;
                        GM_ST(uint8_t, ((uint8_t *)&t291 + 0), ((uint8_t)16ULL));
                        gm_b16_8 t292 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t289, t290);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t293 = gm_l8;
                        gm_tjbmaq4d1oucg t294;
                        GM_ST(uint8_t, (uint8_t *)&t294 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t294 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t294 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t294 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t294 + 0), t291);
                        GM_ST(gm_b16_8, ((uint8_t *)&t294 + 8), t292);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t294 + 24), t293);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t294);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb23:;
                {
                    uint8_t t295 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t296 = (uint8_t)(t295 == ((uint8_t)17ULL));
                    if (!t296) {
                        goto gm_lb24;
                    }
                    {
                        gm_t88rcucg1b7uk t297 = gm_l8;
                        gm_t9qkh0rsooc8d t298;
                        GM_ST(uint8_t, ((uint8_t *)&t298 + 0), ((uint8_t)17ULL));
                        gm_b16_8 t299 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t300 = gm_l8;
                        gm_tjbmaq4d1oucg t301;
                        GM_ST(uint8_t, (uint8_t *)&t301 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t301 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t301 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t301 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t301 + 0), t298);
                        GM_ST(gm_b16_8, ((uint8_t *)&t301 + 8), t299);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t301 + 24), t300);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t301);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t303 = (uint8_t)(t302 == ((uint8_t)18ULL));
                    if (!t303) {
                        goto gm_lb25;
                    }
                    {
                        gm_t88rcucg1b7uk t304 = gm_l14;
                        gm_t88rcucg1b7uk t305 = gm_l17;
                        gm_t9qkh0rsooc8d t306;
                        GM_ST(uint8_t, ((uint8_t *)&t306 + 0), ((uint8_t)18ULL));
                        gm_b16_8 t307 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t304, t305);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t308 = gm_l8;
                        gm_tjbmaq4d1oucg t309;
                        GM_ST(uint8_t, (uint8_t *)&t309 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t309 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t309 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t309 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t309 + 0), t306);
                        GM_ST(gm_b16_8, ((uint8_t *)&t309 + 8), t307);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t309 + 24), t308);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t309);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb25:;
                {
                    uint8_t t310 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t311 = (uint8_t)(t310 == ((uint8_t)19ULL));
                    if (!t311) {
                        goto gm_lb26;
                    }
                    {
                        gm_t88rcucg1b7uk t312 = gm_l8;
                        gm_t88rcucg1b7uk t313 = gm_l9;
                        gm_t9qkh0rsooc8d t314;
                        GM_ST(uint8_t, ((uint8_t *)&t314 + 0), ((uint8_t)19ULL));
                        gm_b16_8 t315 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t312, t313);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t316 = gm_l8;
                        gm_tjbmaq4d1oucg t317;
                        GM_ST(uint8_t, (uint8_t *)&t317 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t317 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t317 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t317 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t317 + 0), t314);
                        GM_ST(gm_b16_8, ((uint8_t *)&t317 + 8), t315);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t317 + 24), t316);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t317);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb26:;
                {
                    uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t319 = (uint8_t)(t318 == ((uint8_t)20ULL));
                    if (!t319) {
                        goto gm_lb27;
                    }
                    {
                        gm_t88rcucg1b7uk t320 = gm_l8;
                        gm_t9qkh0rsooc8d t321;
                        GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)20ULL));
                        gm_b16_8 t322 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t320);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t323 = gm_l8;
                        gm_tjbmaq4d1oucg t324;
                        GM_ST(uint8_t, (uint8_t *)&t324 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t324 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t324 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t324 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t324 + 0), t321);
                        GM_ST(gm_b16_8, ((uint8_t *)&t324 + 8), t322);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t324 + 24), t323);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t324);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb27:;
                {
                    uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t326 = (uint8_t)(t325 == ((uint8_t)21ULL));
                    if (!t326) {
                        goto gm_lb28;
                    }
                    {
                        gm_t88rcucg1b7uk t327 = gm_l13;
                        gm_t9qkh0rsooc8d t328;
                        GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)21ULL));
                        gm_b16_8 t329 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t327);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t330 = gm_l8;
                        gm_tjbmaq4d1oucg t331;
                        GM_ST(uint8_t, (uint8_t *)&t331 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t331 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t331 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t331 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t331 + 0), t328);
                        GM_ST(gm_b16_8, ((uint8_t *)&t331 + 8), t329);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t331 + 24), t330);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t331);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb28:;
                {
                    uint8_t t332 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t333 = (uint8_t)(t332 == ((uint8_t)22ULL));
                    if (!t333) {
                        goto gm_lb29;
                    }
                    {
                        gm_t88rcucg1b7uk t334 = gm_l14;
                        gm_t88rcucg1b7uk t335 = gm_l13;
                        gm_t9qkh0rsooc8d t336;
                        GM_ST(uint8_t, ((uint8_t *)&t336 + 0), ((uint8_t)22ULL));
                        gm_b16_8 t337 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t334, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t338 = gm_l8;
                        gm_tjbmaq4d1oucg t339;
                        GM_ST(uint8_t, (uint8_t *)&t339 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t339 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t339 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t339 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t339 + 0), t336);
                        GM_ST(gm_b16_8, ((uint8_t *)&t339 + 8), t337);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t339 + 24), t338);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t339);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb29:;
                {
                    uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t341 = (uint8_t)(t340 == ((uint8_t)23ULL));
                    if (!t341) {
                        goto gm_lb30;
                    }
                    {
                        gm_t88rcucg1b7uk t342 = gm_l14;
                        gm_t88rcucg1b7uk t343 = gm_l13;
                        gm_t9qkh0rsooc8d t344;
                        GM_ST(uint8_t, ((uint8_t *)&t344 + 0), ((uint8_t)23ULL));
                        gm_b16_8 t345 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t342, t343);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t346 = gm_l8;
                        gm_tjbmaq4d1oucg t347;
                        GM_ST(uint8_t, (uint8_t *)&t347 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t347 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t347 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t347 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t347 + 0), t344);
                        GM_ST(gm_b16_8, ((uint8_t *)&t347 + 8), t345);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t347 + 24), t346);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t347);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t348 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t349 = (uint8_t)(t348 == ((uint8_t)24ULL));
                    if (!t349) {
                        goto gm_lb31;
                    }
                    {
                        gm_t88rcucg1b7uk t350 = gm_l14;
                        gm_t88rcucg1b7uk t351 = gm_l14;
                        gm_t9qkh0rsooc8d t352;
                        GM_ST(uint8_t, ((uint8_t *)&t352 + 0), ((uint8_t)24ULL));
                        gm_b16_8 t353 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t350, t351);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t354 = gm_l8;
                        gm_tjbmaq4d1oucg t355;
                        GM_ST(uint8_t, (uint8_t *)&t355 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t355 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t355 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t355 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t355 + 0), t352);
                        GM_ST(gm_b16_8, ((uint8_t *)&t355 + 8), t353);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t355 + 24), t354);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t355);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb31:;
                {
                    uint8_t t356 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t357 = (uint8_t)(t356 == ((uint8_t)25ULL));
                    if (!t357) {
                        goto gm_lb32;
                    }
                    {
                        gm_t88rcucg1b7uk t358 = gm_l14;
                        gm_t88rcucg1b7uk t359 = gm_l10;
                        gm_t9qkh0rsooc8d t360;
                        GM_ST(uint8_t, ((uint8_t *)&t360 + 0), ((uint8_t)25ULL));
                        gm_b16_8 t361 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t358, t359);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t362 = gm_l8;
                        gm_tjbmaq4d1oucg t363;
                        GM_ST(uint8_t, (uint8_t *)&t363 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t363 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t363 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t363 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t363 + 0), t360);
                        GM_ST(gm_b16_8, ((uint8_t *)&t363 + 8), t361);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t363 + 24), t362);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t363);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb32:;
                {
                    uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t365 = (uint8_t)(t364 == ((uint8_t)26ULL));
                    if (!t365) {
                        goto gm_lb33;
                    }
                    {
                        gm_t88rcucg1b7uk t366 = gm_l14;
                        gm_t88rcucg1b7uk t367 = gm_l8;
                        gm_t9qkh0rsooc8d t368;
                        GM_ST(uint8_t, ((uint8_t *)&t368 + 0), ((uint8_t)26ULL));
                        gm_b16_8 t369 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t366, t367);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t370 = gm_l8;
                        gm_tjbmaq4d1oucg t371;
                        GM_ST(uint8_t, (uint8_t *)&t371 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t371 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t371 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t371 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t371 + 0), t368);
                        GM_ST(gm_b16_8, ((uint8_t *)&t371 + 8), t369);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t371 + 24), t370);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t371);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb33:;
                {
                    uint8_t t372 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t373 = (uint8_t)(t372 == ((uint8_t)27ULL));
                    if (!t373) {
                        goto gm_lb34;
                    }
                    {
                        gm_t88rcucg1b7uk t374 = gm_l14;
                        gm_t88rcucg1b7uk t375 = gm_l11;
                        gm_t9qkh0rsooc8d t376;
                        GM_ST(uint8_t, ((uint8_t *)&t376 + 0), ((uint8_t)27ULL));
                        gm_b16_8 t377 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t374, t375);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t378 = gm_l8;
                        gm_tjbmaq4d1oucg t379;
                        GM_ST(uint8_t, (uint8_t *)&t379 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t379 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t379 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t379 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t379 + 0), t376);
                        GM_ST(gm_b16_8, ((uint8_t *)&t379 + 8), t377);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t379 + 24), t378);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t379);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb34:;
                {
                    uint8_t t380 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t381 = (uint8_t)(t380 == ((uint8_t)28ULL));
                    if (!t381) {
                        goto gm_lb35;
                    }
                    {
                        gm_t88rcucg1b7uk t382 = gm_l14;
                        gm_t88rcucg1b7uk t383 = gm_l11;
                        gm_t9qkh0rsooc8d t384;
                        GM_ST(uint8_t, ((uint8_t *)&t384 + 0), ((uint8_t)28ULL));
                        gm_b16_8 t385 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t382, t383);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t386 = gm_l8;
                        gm_tjbmaq4d1oucg t387;
                        GM_ST(uint8_t, (uint8_t *)&t387 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t387 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t387 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t387 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t387 + 0), t384);
                        GM_ST(gm_b16_8, ((uint8_t *)&t387 + 8), t385);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t387 + 24), t386);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t387);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb35:;
                {
                    uint8_t t388 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t389 = (uint8_t)(t388 == ((uint8_t)29ULL));
                    if (!t389) {
                        goto gm_lb36;
                    }
                    {
                        gm_t88rcucg1b7uk t390 = gm_l8;
                        gm_t9qkh0rsooc8d t391;
                        GM_ST(uint8_t, ((uint8_t *)&t391 + 0), ((uint8_t)29ULL));
                        gm_b16_8 t392 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t390);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t393 = gm_l8;
                        gm_tjbmaq4d1oucg t394;
                        GM_ST(uint8_t, (uint8_t *)&t394 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t394 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t394 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t394 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t394 + 0), t391);
                        GM_ST(gm_b16_8, ((uint8_t *)&t394 + 8), t392);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t394 + 24), t393);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t394);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb36:;
            }
            {
                {
                    uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t396 = (uint8_t)(t395 == ((uint8_t)30ULL));
                    if (!t396) {
                        goto gm_lb37;
                    }
                    {
                        gm_t88rcucg1b7uk t397 = gm_l8;
                        gm_t9qkh0rsooc8d t398;
                        GM_ST(uint8_t, ((uint8_t *)&t398 + 0), ((uint8_t)30ULL));
                        gm_b16_8 t399 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t397);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t400 = gm_l8;
                        gm_tjbmaq4d1oucg t401;
                        GM_ST(uint8_t, (uint8_t *)&t401 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t401 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t401 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t401 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t401 + 0), t398);
                        GM_ST(gm_b16_8, ((uint8_t *)&t401 + 8), t399);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t401 + 24), t400);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t401);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb37:;
                {
                    uint8_t t402 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t403 = (uint8_t)(t402 == ((uint8_t)31ULL));
                    if (!t403) {
                        goto gm_lb38;
                    }
                    {
                        gm_t88rcucg1b7uk t404 = gm_l8;
                        gm_t88rcucg1b7uk t405 = gm_l14;
                        gm_t9qkh0rsooc8d t406;
                        GM_ST(uint8_t, ((uint8_t *)&t406 + 0), ((uint8_t)31ULL));
                        gm_b16_8 t407 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t404, t405);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t408 = gm_l8;
                        gm_tjbmaq4d1oucg t409;
                        GM_ST(uint8_t, (uint8_t *)&t409 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t409 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t409 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t409 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t409 + 0), t406);
                        GM_ST(gm_b16_8, ((uint8_t *)&t409 + 8), t407);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t409 + 24), t408);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t409);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb38:;
                {
                    uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t411 = (uint8_t)(t410 == ((uint8_t)32ULL));
                    if (!t411) {
                        goto gm_lb39;
                    }
                    {
                        gm_t88rcucg1b7uk t412 = gm_l8;
                        gm_t88rcucg1b7uk t413 = gm_l13;
                        gm_t9qkh0rsooc8d t414;
                        GM_ST(uint8_t, ((uint8_t *)&t414 + 0), ((uint8_t)32ULL));
                        gm_b16_8 t415 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t412, t413);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t416 = gm_l8;
                        gm_tjbmaq4d1oucg t417;
                        GM_ST(uint8_t, (uint8_t *)&t417 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t417 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t417 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t417 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t417 + 0), t414);
                        GM_ST(gm_b16_8, ((uint8_t *)&t417 + 8), t415);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t417 + 24), t416);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t417);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb39:;
                {
                    uint8_t t418 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t419 = (uint8_t)(t418 == ((uint8_t)33ULL));
                    if (!t419) {
                        goto gm_lb40;
                    }
                    {
                        gm_t88rcucg1b7uk t420 = gm_l8;
                        gm_t9qkh0rsooc8d t421;
                        GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)33ULL));
                        gm_b16_8 t422 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t420);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t423 = gm_l8;
                        gm_tjbmaq4d1oucg t424;
                        GM_ST(uint8_t, (uint8_t *)&t424 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t424 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t424 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t424 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t424 + 0), t421);
                        GM_ST(gm_b16_8, ((uint8_t *)&t424 + 8), t422);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t424 + 24), t423);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t424);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb40:;
                {
                    uint8_t t425 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t426 = (uint8_t)(t425 == ((uint8_t)34ULL));
                    if (!t426) {
                        goto gm_lb41;
                    }
                    {
                        gm_t88rcucg1b7uk t427 = gm_l8;
                        gm_t88rcucg1b7uk t428 = gm_l10;
                        gm_t9qkh0rsooc8d t429;
                        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)34ULL));
                        gm_b16_8 t430 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t427, t428);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t431 = gm_l8;
                        gm_tjbmaq4d1oucg t432;
                        GM_ST(uint8_t, (uint8_t *)&t432 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t432 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t432 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t432 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t432 + 0), t429);
                        GM_ST(gm_b16_8, ((uint8_t *)&t432 + 8), t430);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t432 + 24), t431);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t432);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb41:;
                {
                    uint8_t t433 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t434 = (uint8_t)(t433 == ((uint8_t)35ULL));
                    if (!t434) {
                        goto gm_lb42;
                    }
                    {
                        gm_t88rcucg1b7uk t435 = gm_l8;
                        gm_t88rcucg1b7uk t436 = gm_l9;
                        gm_t88rcucg1b7uk t437 = gm_l9;
                        gm_t9qkh0rsooc8d t438;
                        GM_ST(uint8_t, ((uint8_t *)&t438 + 0), ((uint8_t)35ULL));
                        gm_b16_8 t439 = gm_f_tys3_rfsl91n_sso7d0d((void *)NULL, cx, NULL, t435, t436, t437);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t440 = gm_l8;
                        gm_tjbmaq4d1oucg t441;
                        GM_ST(uint8_t, (uint8_t *)&t441 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t441 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t441 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t441 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t441 + 0), t438);
                        GM_ST(gm_b16_8, ((uint8_t *)&t441 + 8), t439);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t441 + 24), t440);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t441);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb42:;
            }
            {
                {
                    uint8_t t442 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t443 = (uint8_t)(t442 == ((uint8_t)36ULL));
                    if (!t443) {
                        goto gm_lb43;
                    }
                    {
                        gm_t88rcucg1b7uk t444 = gm_l8;
                        gm_t88rcucg1b7uk t445 = gm_l13;
                        gm_t9qkh0rsooc8d t446;
                        GM_ST(uint8_t, ((uint8_t *)&t446 + 0), ((uint8_t)36ULL));
                        gm_b16_8 t447 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t444, t445);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t448 = gm_l8;
                        gm_tjbmaq4d1oucg t449;
                        GM_ST(uint8_t, (uint8_t *)&t449 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t449 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t449 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t449 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t449 + 0), t446);
                        GM_ST(gm_b16_8, ((uint8_t *)&t449 + 8), t447);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t449 + 24), t448);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t449);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb43:;
                {
                    uint8_t t450 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t451 = (uint8_t)(t450 == ((uint8_t)37ULL));
                    if (!t451) {
                        goto gm_lb44;
                    }
                    {
                        void * t452 = gm_l0;
                        gm_t88rcucg1b7uk t453 = gm_l14;
                        gm_tbngattl1fo51 t454;
                        GM_ST(uint8_t, (uint8_t *)&t454 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t454 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t454 + 0), ((uint8_t)1));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t454 + 4), t453);
                        gm_tlehlk3mrhb8h t455;
                        memset(&t455, 0, sizeof t455);
                        GM_ST(uint8_t, ((uint8_t *)&t455 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t455 + 8), t454);
                        gm_t88rcucg1b7uk t456 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t452, &t455);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l19 = t456;
                    }
                    {
                        gm_t88rcucg1b7uk t457 = gm_l19;
                        gm_t88rcucg1b7uk t458 = gm_l19;
                        gm_t88rcucg1b7uk t459 = gm_l14;
                        gm_t88rcucg1b7uk t460 = gm_l14;
                        gm_t88rcucg1b7uk t461 = gm_l10;
                        gm_t9qkh0rsooc8d t462;
                        GM_ST(uint8_t, ((uint8_t *)&t462 + 0), ((uint8_t)37ULL));
                        gm_b16_8 t463 = gm_f_tys5_4sua51g_sso7d0d((void *)NULL, cx, NULL, t457, t458, t459, t460, t461);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t464 = gm_l8;
                        gm_tjbmaq4d1oucg t465;
                        GM_ST(uint8_t, (uint8_t *)&t465 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t465 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t465 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t465 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t465 + 0), t462);
                        GM_ST(gm_b16_8, ((uint8_t *)&t465 + 8), t463);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t465 + 24), t464);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t465);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb44:;
                {
                    uint8_t t466 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t467 = (uint8_t)(t466 == ((uint8_t)38ULL));
                    if (!t467) {
                        goto gm_lb45;
                    }
                    {
                        gm_t88rcucg1b7uk t468 = gm_l8;
                        gm_t88rcucg1b7uk t469 = gm_l14;
                        gm_t9qkh0rsooc8d t470;
                        GM_ST(uint8_t, ((uint8_t *)&t470 + 0), ((uint8_t)38ULL));
                        gm_b16_8 t471 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t468, t469);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t472 = gm_l8;
                        gm_tjbmaq4d1oucg t473;
                        GM_ST(uint8_t, (uint8_t *)&t473 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t473 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t473 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t473 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t473 + 0), t470);
                        GM_ST(gm_b16_8, ((uint8_t *)&t473 + 8), t471);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t473 + 24), t472);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t473);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb45:;
                {
                    uint8_t t474 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t475 = (uint8_t)(t474 == ((uint8_t)39ULL));
                    if (!t475) {
                        goto gm_lb46;
                    }
                    {
                        gm_t88rcucg1b7uk t476 = gm_l8;
                        gm_t9qkh0rsooc8d t477;
                        GM_ST(uint8_t, ((uint8_t *)&t477 + 0), ((uint8_t)39ULL));
                        gm_b16_8 t478 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t476);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t479 = gm_l8;
                        gm_tjbmaq4d1oucg t480;
                        GM_ST(uint8_t, (uint8_t *)&t480 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t480 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t480 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t480 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t480 + 0), t477);
                        GM_ST(gm_b16_8, ((uint8_t *)&t480 + 8), t478);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t480 + 24), t479);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t480);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb46:;
                {
                    uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t482 = (uint8_t)(t481 == ((uint8_t)40ULL));
                    if (!t482) {
                        goto gm_lb47;
                    }
                    {
                        gm_t88rcucg1b7uk t483 = gm_l8;
                        gm_t88rcucg1b7uk t484 = gm_l13;
                        gm_t9qkh0rsooc8d t485;
                        GM_ST(uint8_t, ((uint8_t *)&t485 + 0), ((uint8_t)40ULL));
                        gm_b16_8 t486 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t483, t484);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t487 = gm_l8;
                        gm_tjbmaq4d1oucg t488;
                        GM_ST(uint8_t, (uint8_t *)&t488 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t488 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t488 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t488 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t488 + 0), t485);
                        GM_ST(gm_b16_8, ((uint8_t *)&t488 + 8), t486);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t488 + 24), t487);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t488);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb47:;
            }
            {
                {
                    uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t490 = (uint8_t)(t489 == ((uint8_t)41ULL));
                    if (!t490) {
                        goto gm_lb48;
                    }
                    {
                        gm_t88rcucg1b7uk t491 = gm_l8;
                        gm_t9qkh0rsooc8d t492;
                        GM_ST(uint8_t, ((uint8_t *)&t492 + 0), ((uint8_t)41ULL));
                        gm_b16_8 t493 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t491);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t494 = gm_l8;
                        gm_tjbmaq4d1oucg t495;
                        GM_ST(uint8_t, (uint8_t *)&t495 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t495 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t495 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t495 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t495 + 0), t492);
                        GM_ST(gm_b16_8, ((uint8_t *)&t495 + 8), t493);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t495 + 24), t494);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t495);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb48:;
                {
                    uint8_t t496 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t497 = (uint8_t)(t496 == ((uint8_t)42ULL));
                    if (!t497) {
                        goto gm_lb49;
                    }
                    {
                        gm_t88rcucg1b7uk t498 = gm_l8;
                        gm_t9qkh0rsooc8d t499;
                        GM_ST(uint8_t, ((uint8_t *)&t499 + 0), ((uint8_t)42ULL));
                        gm_b16_8 t500 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t498);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t501 = gm_l8;
                        gm_tjbmaq4d1oucg t502;
                        GM_ST(uint8_t, (uint8_t *)&t502 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t502 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t502 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t502 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t502 + 0), t499);
                        GM_ST(gm_b16_8, ((uint8_t *)&t502 + 8), t500);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t502 + 24), t501);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t502);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb49:;
                {
                    uint8_t t503 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t504 = (uint8_t)(t503 == ((uint8_t)43ULL));
                    if (!t504) {
                        goto gm_lb50;
                    }
                    {
                        gm_t88rcucg1b7uk t505 = gm_l8;
                        gm_t9qkh0rsooc8d t506;
                        GM_ST(uint8_t, ((uint8_t *)&t506 + 0), ((uint8_t)43ULL));
                        gm_b16_8 t507 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t505);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t508 = gm_l8;
                        gm_tjbmaq4d1oucg t509;
                        GM_ST(uint8_t, (uint8_t *)&t509 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t509 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t509 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t509 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t509 + 0), t506);
                        GM_ST(gm_b16_8, ((uint8_t *)&t509 + 8), t507);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t509 + 24), t508);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t509);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb50:;
                {
                    uint8_t t510 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t511 = (uint8_t)(t510 == ((uint8_t)44ULL));
                    if (!t511) {
                        goto gm_lb51;
                    }
                    {
                        gm_b16_8 t512 = gm_l18;
                        void * t513 = gm_l0;
                        gm_t88rcucg1b7uk t514 = gm_l14;
                        gm_tbngattl1fo51 t515;
                        GM_ST(uint8_t, (uint8_t *)&t515 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t515 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t515 + 0), ((uint8_t)1));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t515 + 4), t514);
                        gm_t9qkh0rsooc8d t516;
                        GM_ST(uint8_t, ((uint8_t *)&t516 + 0), ((uint8_t)44ULL));
                        gm_tlehlk3mrhb8h t517;
                        memset(&t517, 0, sizeof t517);
                        GM_ST(uint8_t, ((uint8_t *)&t517 + 0), ((uint8_t)10ULL));
                        GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t517 + 8), t515);
                        gm_t88rcucg1b7uk t518 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t513, &t517);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tjbmaq4d1oucg t519;
                        GM_ST(uint8_t, (uint8_t *)&t519 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t519 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t519 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t519 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t519 + 0), t516);
                        GM_ST(gm_b16_8, ((uint8_t *)&t519 + 8), t512);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t519 + 24), t518);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t519);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb51:;
                {
                    uint8_t t520 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t521 = (uint8_t)(t520 == ((uint8_t)45ULL));
                    if (!t521) {
                        goto gm_lb52;
                    }
                    {
                        gm_t88rcucg1b7uk t522 = gm_l14;
                        gm_t9qkh0rsooc8d t523;
                        GM_ST(uint8_t, ((uint8_t *)&t523 + 0), ((uint8_t)45ULL));
                        gm_b16_8 t524 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t522);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t525 = gm_l0;
                        gm_t88rcucg1b7uk t526 = gm_l14;
                        gm_t88rcucg1b7uk t527 = gm_f_optional_rh6okj3_sso7d0d((void *)NULL, cx, NULL, t525, t526);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tjbmaq4d1oucg t528;
                        GM_ST(uint8_t, (uint8_t *)&t528 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t528 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t528 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t528 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t528 + 0), t523);
                        GM_ST(gm_b16_8, ((uint8_t *)&t528 + 8), t524);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t528 + 24), t527);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t528);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb52:;
                {
                    uint8_t t529 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t530 = (uint8_t)(t529 == ((uint8_t)46ULL));
                    if (!t530) {
                        goto gm_lb53;
                    }
                    {
                        gm_t88rcucg1b7uk t531 = gm_l12;
                        gm_t9qkh0rsooc8d t532;
                        GM_ST(uint8_t, ((uint8_t *)&t532 + 0), ((uint8_t)46ULL));
                        gm_b16_8 t533 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t531);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t534 = gm_l16;
                        gm_tjbmaq4d1oucg t535;
                        GM_ST(uint8_t, (uint8_t *)&t535 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t535 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t535 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t535 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t535 + 0), t532);
                        GM_ST(gm_b16_8, ((uint8_t *)&t535 + 8), t533);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t535 + 24), t534);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t535);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb53:;
            }
            {
                {
                    uint8_t t536 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t537 = (uint8_t)(t536 == ((uint8_t)47ULL));
                    if (!t537) {
                        goto gm_lb54;
                    }
                    {
                        gm_t88rcucg1b7uk t538 = gm_l15;
                        gm_t88rcucg1b7uk t539 = gm_l15;
                        gm_t9qkh0rsooc8d t540;
                        GM_ST(uint8_t, ((uint8_t *)&t540 + 0), ((uint8_t)47ULL));
                        gm_b16_8 t541 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t538, t539);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t542 = gm_l8;
                        gm_tjbmaq4d1oucg t543;
                        GM_ST(uint8_t, (uint8_t *)&t543 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t543 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t543 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t543 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t543 + 0), t540);
                        GM_ST(gm_b16_8, ((uint8_t *)&t543 + 8), t541);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t543 + 24), t542);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t543);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb54:;
                {
                    uint8_t t544 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t545 = (uint8_t)(t544 == ((uint8_t)48ULL));
                    if (!t545) {
                        goto gm_lb55;
                    }
                    {
                        gm_t88rcucg1b7uk t546 = gm_l8;
                        gm_t9qkh0rsooc8d t547;
                        GM_ST(uint8_t, ((uint8_t *)&t547 + 0), ((uint8_t)48ULL));
                        gm_b16_8 t548 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t546);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t549 = gm_l8;
                        gm_tjbmaq4d1oucg t550;
                        GM_ST(uint8_t, (uint8_t *)&t550 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t550 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t550 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t550 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t550 + 0), t547);
                        GM_ST(gm_b16_8, ((uint8_t *)&t550 + 8), t548);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t550 + 24), t549);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t550);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb55:;
                {
                    uint8_t t551 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t552 = (uint8_t)(t551 == ((uint8_t)49ULL));
                    if (!t552) {
                        goto gm_lb56;
                    }
                    {
                        gm_t88rcucg1b7uk t553 = gm_l8;
                        gm_t9qkh0rsooc8d t554;
                        GM_ST(uint8_t, ((uint8_t *)&t554 + 0), ((uint8_t)49ULL));
                        gm_b16_8 t555 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t553);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t556 = gm_l8;
                        gm_tjbmaq4d1oucg t557;
                        GM_ST(uint8_t, (uint8_t *)&t557 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t557 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t557 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t557 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t557 + 0), t554);
                        GM_ST(gm_b16_8, ((uint8_t *)&t557 + 8), t555);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t557 + 24), t556);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t557);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb56:;
                {
                    uint8_t t558 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t559 = (uint8_t)(t558 == ((uint8_t)50ULL));
                    if (!t559) {
                        goto gm_lb57;
                    }
                    {
                        gm_b16_8 t560 = gm_l18;
                        gm_t88rcucg1b7uk t561 = gm_l16;
                        gm_t9qkh0rsooc8d t562;
                        GM_ST(uint8_t, ((uint8_t *)&t562 + 0), ((uint8_t)50ULL));
                        gm_tjbmaq4d1oucg t563;
                        GM_ST(uint8_t, (uint8_t *)&t563 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t563 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t563 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t563 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t563 + 0), t562);
                        GM_ST(gm_b16_8, ((uint8_t *)&t563 + 8), t560);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t563 + 24), t561);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t563);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb57:;
                {
                    uint8_t t564 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t565 = (uint8_t)(t564 == ((uint8_t)51ULL));
                    if (!t565) {
                        goto gm_lb58;
                    }
                    {
                        void * t566 = gm_l0;
                        gm_t88rcucg1b7uk t567 = gm_l10;
                        gm_t9qkh0rsooc8d t568;
                        GM_ST(uint8_t, ((uint8_t *)&t568 + 0), ((uint8_t)51ULL));
                        gm_t88rcucg1b7uk t569 = gm_f_ptr_t1h2m2d_sso7d0d((void *)NULL, cx, NULL, t566, ((uint8_t)0), t567);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t570 = gm_l10;
                        gm_t88rcucg1b7uk t571 = gm_l8;
                        gm_b16_8 t572 = gm_f_tys3_rfsl91n_sso7d0d((void *)NULL, cx, NULL, t569, t570, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t573 = gm_l8;
                        gm_tjbmaq4d1oucg t574;
                        GM_ST(uint8_t, (uint8_t *)&t574 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t574 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t574 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t574 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t574 + 0), t568);
                        GM_ST(gm_b16_8, ((uint8_t *)&t574 + 8), t572);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t574 + 24), t573);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t574);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb58:;
                {
                    uint8_t t575 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t576 = (uint8_t)(t575 == ((uint8_t)52ULL));
                    if (!t576) {
                        goto gm_lb59;
                    }
                    {
                        void * t577 = gm_l0;
                        gm_t88rcucg1b7uk t578 = gm_l10;
                        gm_t9qkh0rsooc8d t579;
                        GM_ST(uint8_t, ((uint8_t *)&t579 + 0), ((uint8_t)52ULL));
                        gm_t88rcucg1b7uk t580 = gm_f_ptr_t1h2m2d_sso7d0d((void *)NULL, cx, NULL, t577, ((uint8_t)0), t578);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t581 = gm_l10;
                        gm_b16_8 t582 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t580, t581);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t583 = gm_l8;
                        gm_tjbmaq4d1oucg t584;
                        GM_ST(uint8_t, (uint8_t *)&t584 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t584 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t584 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t584 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t584 + 0), t579);
                        GM_ST(gm_b16_8, ((uint8_t *)&t584 + 8), t582);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t584 + 24), t583);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t584);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb59:;
            }
            {
                {
                    uint8_t t585 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t586 = (uint8_t)(t585 == ((uint8_t)53ULL));
                    if (!t586) {
                        goto gm_lb60;
                    }
                    {
                        gm_b16_8 t587 = gm_l18;
                        gm_t88rcucg1b7uk t588 = gm_l10;
                        gm_t9qkh0rsooc8d t589;
                        GM_ST(uint8_t, ((uint8_t *)&t589 + 0), ((uint8_t)53ULL));
                        gm_tjbmaq4d1oucg t590;
                        GM_ST(uint8_t, (uint8_t *)&t590 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t590 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t590 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t590 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t590 + 0), t589);
                        GM_ST(gm_b16_8, ((uint8_t *)&t590 + 8), t587);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t590 + 24), t588);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t590);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb60:;
                {
                    uint8_t t591 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t592 = (uint8_t)(t591 == ((uint8_t)54ULL));
                    if (!t592) {
                        goto gm_lb61;
                    }
                    {
                        void * t593 = gm_l0;
                        gm_t9qkh0rsooc8d t594;
                        GM_ST(uint8_t, ((uint8_t *)&t594 + 0), ((uint8_t)54ULL));
                        gm_t88rcucg1b7uk t595 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t593, ((uint8_t)1), ((uint16_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t596 = gm_l14;
                        gm_b16_8 t597 = gm_f_tys2_lee81cn_sso7d0d((void *)NULL, cx, NULL, t595, t596);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t598 = gm_l16;
                        gm_tjbmaq4d1oucg t599;
                        GM_ST(uint8_t, (uint8_t *)&t599 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t599 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t599 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t599 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t599 + 0), t594);
                        GM_ST(gm_b16_8, ((uint8_t *)&t599 + 8), t597);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t599 + 24), t598);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t599);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb61:;
                {
                    uint8_t t600 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
                    uint8_t t601 = (uint8_t)(t600 == ((uint8_t)55ULL));
                    if (!t601) {
                        goto gm_lb62;
                    }
                    {
                        void * t602 = gm_l0;
                        gm_t9qkh0rsooc8d t603;
                        GM_ST(uint8_t, ((uint8_t *)&t603 + 0), ((uint8_t)55ULL));
                        gm_t88rcucg1b7uk t604 = gm_f_int_ci6airg_sso7d0d((void *)NULL, cx, NULL, t602, ((uint8_t)1), ((uint16_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t605 = gm_f_tys1_iubdpsh_sso7d0d((void *)NULL, cx, NULL, t604);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t606 = gm_l8;
                        gm_tjbmaq4d1oucg t607;
                        GM_ST(uint8_t, (uint8_t *)&t607 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t607 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t607 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t607 + 28, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t607 + 0), t603);
                        GM_ST(gm_b16_8, ((uint8_t *)&t607 + 8), t605);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t607 + 24), t606);
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 33, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 34, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 36, 0);
                        GM_ST(gm_tjbmaq4d1oucg, ((uint8_t *)&gm_l20), t607);
                        ((uint8_t *)&gm_l20)[32] = 1;
                    }
                    goto gm_lb6;
                }
gm_lb62:;
                gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 59, 5);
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
    gm_tlehlk3mrhb8h gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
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
    void * t25 = (void *)(((uint8_t *)t24) + 440);
    void * t26 = gm_l0;
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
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
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_srclbrqcr0vjbu7, 150, 47);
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
                    gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 150, 38);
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
            void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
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
                            gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 152, 9);
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint64_t t69 = gm_l9;
                    uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t70;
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
            uint8_t t71 = gm_l5;
            uint8_t t72 = (uint8_t)!t71;
            if (!t72) {
                goto gm_lb15;
            }
            void * t73 = gm_l2;
            gm_t88rcucg1b7uk t74 = gm_l4;
            uint8_t t75 = gm_f_is_error_8k27gd1(t73, GM_CONV(gm_csguankko4lmhd, t74));
            uint8_t t76 = (uint8_t)!t75;
            if (!t76) {
                goto gm_lb15;
            }
            void * t77 = gm_l0;
            void * t78 = gm_l1;
            gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 80));
            void * t80 = gm_l0;
            gm_t88rcucg1b7uk t81 = gm_l4;
            gm_b16_8 t82 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t80, t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t83;
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t82);
            gm_b16_8 t84 = gm_f_format_aoqs6rj((void *)NULL, cx, NULL, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
            gm_b0_1 t86 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t77, t79, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb14;
        }
gm_lb15:;
    }
gm_lb14:;
    void * t87 = gm_l3;
    F.ret = t87;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_thread_entry_arg_ntrv19l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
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
    gm_tlehlk3mrhb8h gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tlehlk3mrhb8h gm_l17;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 384));
    void * t19 = (void *)(((uint8_t *)t18) + 8);
    gm_l2 = t19;
    void * t20 = gm_l0;
    void * t21 = gm_l1;
    gm_tkn42u7na3t81 t22;
    memset(&t22, 0, sizeof t22);
    void * t23 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t20, t21, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t23;
    void * t24 = gm_l0;
    void * t25 = (void *)(((uint8_t *)t24) + 440);
    void * t26 = gm_l0;
    void * t27 = GM_LD(void *, (((uint8_t *)t26) + 384));
    void * t28 = gm_l3;
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t28));
    gm_t88rcucg1b7uk t30 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t25, t27, t29);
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
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t39, gm_srclbrqcr0vjbu7, 150, 47);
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
                    gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 150, 38);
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
            void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
            gm_t9805qtonbsag t56 = gm_f_sys_effect_97o96a1_sso7d0d((void *)NULL, cx, NULL, t55);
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
                            gm_trap("no match arm matched the scrutinee", gm_srclbrqcr0vjbu7, 152, 9);
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint64_t t69 = gm_l9;
                    uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t70;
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
            uint8_t t71 = gm_l5;
            uint8_t t72 = (uint8_t)!t71;
            if (!t72) {
                goto gm_lb15;
            }
            void * t73 = gm_l2;
            gm_t88rcucg1b7uk t74 = gm_l4;
            uint8_t t75 = gm_f_is_error_8k27gd1(t73, GM_CONV(gm_csguankko4lmhd, t74));
            uint8_t t76 = (uint8_t)!t75;
            if (!t76) {
                goto gm_lb15;
            }
            void * t77 = gm_l0;
            void * t78 = gm_l1;
            gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 80));
            void * t80 = gm_l0;
            gm_t88rcucg1b7uk t81 = gm_l4;
            gm_b16_8 t82 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t80, t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t83;
            GM_ST(gm_b16_8, ((uint8_t *)&t83 + 0), t82);
            gm_b16_8 t84 = gm_f_format_aoqs6rj_sso7d0d((void *)NULL, cx, NULL, t83);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
            gm_b0_1 t86 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t77, t79, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb14;
        }
gm_lb15:;
    }
gm_lb14:;
    void * t87 = gm_l3;
    F.ret = t87;
    goto gm_fret;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys1_iubdpsh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys2_lee81cn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_tys3_rfsl91n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_tys5_4sua51g_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4) {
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
    gm_f_list_nof7vfj_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l5 = t2;
    void * t3 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t4 = gm_l0;
    gm_b0_1 t5 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t9 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_b0_1 t11 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t13 = gm_l3;
    gm_b0_1 t14 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t15 = (void *)((uint8_t *)&F.l5);
    gm_t88rcucg1b7uk t16 = gm_l4;
    gm_b0_1 t17 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t15, t16);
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
