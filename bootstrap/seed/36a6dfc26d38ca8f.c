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
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; } gm_t2abnvcnt53ot;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
_Static_assert(sizeof(gm_t2abnvcnt53ot) == 4 && _Alignof(gm_t2abnvcnt53ot) == 1 && offsetof(gm_t2abnvcnt53ot, f0) == 0 && offsetof(gm_t2abnvcnt53ot, f1) == 1 && offsetof(gm_t2abnvcnt53ot, f2) == 2 && offsetof(gm_t2abnvcnt53ot, f3) == 3, "layout of `(u8, u8, u8, u8)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_tf5srh4mp4b3i f0; uint8_t f1; uint8_t pe[7]; } gm_th3eueiipivq6;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_tf1bjg81u0glv f0; uint8_t f1; uint8_t pe[7]; } gm_t8sds1gdern44;
typedef struct { gm_tftksr4op114e f0; uint8_t f1; uint8_t pe[7]; } gm_tbqli5v4up09m;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_th3eueiipivq6) == 24 && _Alignof(gm_th3eueiipivq6) == 8 && offsetof(gm_th3eueiipivq6, f0) == 0 && offsetof(gm_th3eueiipivq6, f1) == 16, "layout of `(len: ?u64, is_const: bool)`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t8sds1gdern44) == 32 && _Alignof(gm_t8sds1gdern44) == 8 && offsetof(gm_t8sds1gdern44, f0) == 0 && offsetof(gm_t8sds1gdern44, f1) == 24, "layout of `?VariantCall`");
_Static_assert(sizeof(gm_tbqli5v4up09m) == 48 && _Alignof(gm_tbqli5v4up09m) == 8 && offsetof(gm_tbqli5v4up09m, f0) == 0 && offsetof(gm_tbqli5v4up09m, f1) == 40, "layout of `?(label: string, url: string, next: usize)`");
struct gm_fr_backtick_run_4nutone {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_cells_ud23es9 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_trqfvmjtt4sij l4; /* cur */
    gm_b16_8 ret;
};
struct gm_fr_closing_run_kj0embu {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_code_block_6uq0k78 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_code_span_vblredi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_demote_headings_tf6iqtn {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_b16_8 ret;
};
struct gm_fr_emphasis_into_0e8guvs {
    gm_frame h;
    gm_tftksr4op114e l4; /* l */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_escape_into_fhlr21n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fence_hq2pe32 {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* out */
    gm_b16_8 ret;
};
struct gm_fr_find_close_fapfs1c {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_heading_rm86g4d {
    gm_frame h;
    gm_t8sds1gdern44 ret;
};
struct gm_fr_inline_into_arphbtu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_is_indented_d6n8n8l {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_table_rule_9r0ibck {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_item_marker_kvo4318 {
    gm_frame h;
    gm_th3eueiipivq6 ret;
};
struct gm_fr_join_e7fm1oo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_lines_of_t8v251a {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_link_ihkl4vd {
    gm_frame h;
    gm_tbqli5v4up09m ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_pop_vr08sii {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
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
struct gm_fr_render_fmcurbp {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_render_into_o6canda {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* code */
    gm_trqfvmjtt4sij l9; /* code */
    gm_trqfvmjtt4sij l10; /* quote */
    gm_trqfvmjtt4sij l11; /* para */
    gm_b0_1 ret;
};
struct gm_fr_render_list_cq70hce {
    gm_frame h;
    gm_trqfvmjtt4sij l8; /* body */
    uint64_t ret;
};
struct gm_fr_render_table_67oiva0 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_safe_url_bhj1jha {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_squash_2iiihih {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_starts_block_1sq7tuj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_strip_one_space_smv2rv8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_trim_ebi5drb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_trim_end_2059dot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_trim_start_lj2dhj3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unwrap_lines_59i2isg {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_url_path_ul3c89a {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_write_3bvpoha {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_6a3aen6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_dqbiqk0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_fgbjr48 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_h3ti3fb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_j9u0bpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_ws_at_dchgqis {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_ws_before_jst10le {
    gm_frame h;
    uint64_t ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) uint64_t gm_f_backtick_run_4nutone(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_cells_ud23es9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_cells_ud23es9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_closing_run_kj0embu(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_code_block_6uq0k78(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_code_block_6uq0k78_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_code_span_vblredi(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_demote_headings_tf6iqtn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_demote_headings_tf6iqtn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_emphasis_into_0e8guvs(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_emphasis_into_0e8guvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_eq_ignore_case_qqsqlkn(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_escape_into_fhlr21n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_escape_into_fhlr21n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fence_hq2pe32(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_fence_hq2pe32_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_close_fapfs1c(gm_b16_8 a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_heading_rm86g4d(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_t8sds1gdern44 gm_f_heading_rm86g4d_c(gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_inline_into_arphbtu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_inline_into_arphbtu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_indented_d6n8n8l(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_table_rule_9r0ibck(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_item_marker_kvo4318(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_th3eueiipivq6 gm_f_item_marker_kvo4318_c(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_lines_of_t8v251a(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_lines_of_t8v251a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_link_ihkl4vd(void *gm_out, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_tbqli5v4up09m gm_f_link_ihkl4vd_c(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_fmcurbp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_fmcurbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_into_o6canda(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_into_o6canda_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_render_list_cq70hce(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint64_t gm_f_render_list_cq70hce_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint64_t gm_f_render_table_67oiva0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint64_t gm_f_render_table_67oiva0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_safe_url_bhj1jha(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_squash_2iiihih(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_squash_2iiihih_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_starts_block_1sq7tuj(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_strip_one_space_smv2rv8(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_ebi5drb(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_2059dot(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_lj2dhj3(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_unwrap_lines_59i2isg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_unwrap_lines_59i2isg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_url_path_ul3c89a(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_url_path_ul3c89a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3bvpoha(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3bvpoha_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_5qef5td_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6a3aen6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6a3aen6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fgbjr48(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fgbjr48_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3ti3fb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3ti3fb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_j9u0bpk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_j9u0bpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_uqn5uk3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint64_t gm_f_ws_at_dchgqis(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) uint64_t gm_f_ws_before_jst10le(gm_b16_8 a0, uint64_t a1);
extern const uint8_t gm_s0c4i5le3mc2l[23];
extern const uint8_t gm_s0u0sleiibm5v[3];
extern const uint8_t gm_s1hspsqta2g4h[9];
extern const uint8_t gm_s2bjh3dbncrc8[3];
extern const uint8_t gm_s2r68j08i2lia[5];
extern const uint8_t gm_s2t6ld4n1pdgu[5];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s57l2tgcfr4se[5];
extern const uint8_t gm_s57qe8p5hq2v9[13];
extern const uint8_t gm_s6pceda0js0g8[6];
extern const uint8_t gm_s6u6c6o8c4lg0[5];
extern const uint8_t gm_s7eippa38tft8[7];
extern const uint8_t gm_s7i070auf0cel[6];
extern const uint8_t gm_s7un5bnoqg548[4];
extern const uint8_t gm_s8mnqic20r702[7];
extern const uint8_t gm_savlppb39i8g6[6];
extern const uint8_t gm_sbdlpmcdardns[7];
extern const uint8_t gm_sblomia8fb3mu[20];
extern const uint8_t gm_sc4daeflaltnv[3];
extern const uint8_t gm_sciqh24mne54a[4];
extern const uint8_t gm_scobqq9qv6nnk[6];
extern const uint8_t gm_sdogehgrilpeb[3];
extern const uint8_t gm_sel2d9vtaa0ba[19];
extern const uint8_t gm_senose3qe4tvp[3];
extern const uint8_t gm_sfhb5i19r421v[6];
extern const uint8_t gm_sg344a2p7u6i6[6];
extern const uint8_t gm_sgankvlme129s[3];
extern const uint8_t gm_sgh9e8ka5t0qj[12];
extern const uint8_t gm_sh9j083o80vrk[8];
extern const uint8_t gm_shb921rk4rkpo[5];
extern const uint8_t gm_shnk1stovqggp[5];
extern const uint8_t gm_si413smv36ejf[7];
extern const uint8_t gm_si6fvebhspqjd[15];
extern const uint8_t gm_siselrhsqskvi[6];
extern const uint8_t gm_sj2pdhqdnnh86[3];
extern const uint8_t gm_sj6g27066vk8v[5];
extern const uint8_t gm_sjeopa747clpb[4];
extern const uint8_t gm_skf4n3tc7nif9[5];
extern const uint8_t gm_skh4rkm9k1elb[8];
extern const uint8_t gm_sld7tlsq8opg9[15];
extern const uint8_t gm_slgiebdce3332[8];
extern const uint8_t gm_slopv2r8r4od2[5];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_sm9cv8e73t8v3[14];
extern const uint8_t gm_sm9lq3mvrfi15[7];
extern const uint8_t gm_smlcnjfj6t3mc[6];
extern const uint8_t gm_snk6krn32vlub[10];
extern const uint8_t gm_snmep73bl34j8[7];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_sojc67e7a19h1[6];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_sr12ukrgmispo[10];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src8pvk8vd1qnr1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssnu9a3et1ilt[6];
extern const uint8_t gm_stq0db711o573[15];
extern const gm_tmpl gm_tpl16gsv91msflc;
extern const gm_tmpl gm_tplai4t67ppan77;
extern const gm_tmpl gm_tpldm28gt81dafq;
extern const gm_tmpl gm_tplkte26oe5429d;
extern const gm_tmpl gm_tplpvmvg9ce66cu;
extern const gm_tmpl gm_tplvdft4iatcp17;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_eqjmccqdb90f(a, b);
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline __attribute__((aligned(4))) uint64_t gm_f_backtick_run_4nutone(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_backtick_run_4nutone F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l1;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t10 * 1));
            uint8_t t12 = ((t11 == ((uint8_t)96ULL)));
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
                if (o15) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 409, 39);
                uint64_t t16 = r14;
                gm_l1 = t16;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t17 = gm_l1;
    F.ret = t17;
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 1);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 1);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_indented_d6n8n8l(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_indented_d6n8n8l F;
    gm_b16_8 gm_l0; /* line */
    GM_STACK_CHECK(&F, 110u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_b16_8 gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_som0q53jqvjh3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    uint8_t t4 = gm_f_starts_with_6vvt01e(t2, t3);
    if (t4) {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6 = gm_f_trim_ebi5drb(t5);
        gm_l2 = t6;
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t8 = (t7 > ((uint64_t)0ULL));
        gm_l1 = t8;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t9 = gm_l1;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_e7fm1oo F;
    gm_b16_8 gm_l0; /* parts */
    gm_b16_8 gm_l1; /* sep */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_e7fm1oo F;
    gm_b16_8 gm_l0; /* parts */
    gm_b16_8 gm_l1; /* sep */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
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
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_epvducg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5nn7ph0();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_vr08sii F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* x */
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
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
    uint64_t t9 = gm_l1;
    uint64_t x12 = t9;
    uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
    if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t13 = r10;
    if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t7) + (uintptr_t)t13 * 16));
    gm_l2 = t14;
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)t16) + 8));
    uint64_t t19 = gm_l1;
    uint64_t x22 = t19;
    uint64_t r20 = (uint64_t)(x22 - ((uint64_t)1ULL)); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t23 = r20;
    uint64_t t24 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t25 = (uintptr_t)t23;
    if (t24 > t25 || t25 > (uintptr_t)t18) gm_trap_slice(t24, t25, t18, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t26 = ((uintptr_t)t23) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t27;
    GM_ST(void *, (uint8_t *)&t27, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(t26));
    GM_ST(gm_b16_8, ((uint8_t *)t15), t27);
    gm_b16_8 t28 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t28);
    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
    uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
    uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_fmcurbp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_render_fmcurbp F;
    gm_b16_8 gm_l0; /* text */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_render_into_o6canda((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_render_fmcurbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_render_fmcurbp F;
    gm_b16_8 gm_l0; /* text */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    gm_b16_8 t3 = gm_l0;
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b0_1 t5 = gm_f_render_into_o6canda_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_strip_one_space_smv2rv8(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_strip_one_space_smv2rv8 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 169u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_th2lqbo77pvsc gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3p0rbs9hc3lg));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(1));
    gm_f_strip_prefix_b4949s8((void *)&gm_l2, t2, t3);
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t4) {
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
        gm_l1 = t5;
    } else {
        gm_b16_8 t6 = gm_l0;
        gm_l1 = t6;
    }
    gm_b16_8 t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_ebi5drb(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_ebi5drb F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_start_lj2dhj3(t2);
    gm_b16_8 t4 = gm_f_trim_end_2059dot(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3bvpoha(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_3bvpoha F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_slgiebdce3332));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl16gsv91msflc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_3bvpoha_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_3bvpoha F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_slgiebdce3332));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl16gsv91msflc), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6a3aen6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_6a3aen6 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si413smv36ejf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(6));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplai4t67ppan77), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_6a3aen6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_6a3aen6 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_si413smv36ejf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(6));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplai4t67ppan77), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_dqbiqk0 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjeopa747clpb));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvdft4iatcp17), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_dqbiqk0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_dqbiqk0 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sjeopa747clpb));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(3));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplvdft4iatcp17), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fgbjr48(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_fgbjr48 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sojc67e7a19h1));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplpvmvg9ce66cu), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_fgbjr48_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_fgbjr48 F;
    void * gm_l0; /* l */
    gm_tnpifv20irnph gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tnpifv20irnph t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sojc67e7a19h1));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplpvmvg9ce66cu), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3ti3fb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_h3ti3fb F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sh9j083o80vrk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_uqn5uk3((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldm28gt81dafq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_h3ti3fb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_write_h3ti3fb F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sh9j083o80vrk));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(7));
    gm_b0_1 t5 = gm_f_write_uqn5uk3_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpldm28gt81dafq), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_j9u0bpk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_j9u0bpk F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sfhb5i19r421v));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_5qef5td((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplkte26oe5429d), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_j9u0bpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4ce0jd3tdro4 a1) {
    struct gm_fr_write_j9u0bpk F;
    void * gm_l0; /* l */
    gm_t4ce0jd3tdro4 gm_l1; /* args */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t4ce0jd3tdro4 t3 = gm_l1;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sfhb5i19r421v));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_5qef5td_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplkte26oe5429d), t4);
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
extern __attribute__((aligned(4))) uint64_t gm_f_backtick_run_4nutone(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_cells_ud23es9(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_cells_ud23es9 F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* t */
    uint64_t gm_l2; /* skip */
    uint64_t gm_l5; /* i */
    uint8_t gm_l6; /* c */
    GM_STACK_CHECK(&F, 729u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l7;
    gm_b16_8 t10 = gm_l0;
    gm_b16_8 t11 = gm_f_trim_ebi5drb(t10);
    gm_l1 = t11;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l2;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t17 = gm_l2;
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t17 * 1));
            uint8_t t19 = ((t18 == ((uint8_t)124ULL)));
            if (!t19) {
                goto gm_lb1;
            }
            {
                uint64_t t20 = gm_l2;
                uint64_t r21; bool o22 = __builtin_add_overflow(t20, ((uint64_t)1ULL), &r21);
                if (o22) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 334, 45);
                uint64_t t23 = r21;
                gm_l2 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t26 = gm_l2;
    uint64_t t27 = (uintptr_t)t26;
    uint64_t t28 = (uintptr_t)t25;
    if (t27 > t28 || t28 > (uintptr_t)t25) gm_trap_slice(t27, t28, t25, gm_src8pvk8vd1qnr1, 335, 9);
    uint64_t t29 = ((uintptr_t)t25) - (uintptr_t)t26;
    gm_b16_8 t30;
    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t24 + (uintptr_t)t26 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
    gm_l1 = t30;
    gm_b16_8 t31 = gm_l1;
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s2u5posfkbgnq));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
    uint8_t t33 = gm_f_ends_with_biriu5l(t31, t32);
    if (t33) {
        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t x39 = t36;
        uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
        if (o38) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 336, 36);
        uint64_t t40 = r37;
        uint64_t t41 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t42 = (uintptr_t)t40;
        if (t41 > t42 || t42 > (uintptr_t)t35) gm_trap_slice(t41, t42, t35, gm_src8pvk8vd1qnr1, 336, 31);
        uint64_t t43 = ((uintptr_t)t40) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t44;
        GM_ST(void *, (uint8_t *)&t44, (void *)(((uint8_t *)t34 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(t43));
        gm_l1 = t44;
    }
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_epvducg((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t45;
    }
    {
        gm_trqfvmjtt4sij t46;
        gm_f_list_uvfu1k1((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t46;
    }
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l5;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb4;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t52 = gm_l5;
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t50) + (uintptr_t)t52 * 1));
                gm_l6 = t53;
                {
                    {
                        uint8_t t54 = gm_l6;
                        uint8_t t55 = ((t54 == ((uint8_t)92ULL)));
                        if (!t55) {
                            goto gm_lb8;
                        }
                        void * t56 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t58 = gm_l5;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 342, 32);
                        uint64_t t61 = r59;
                        uint8_t t62 = (t61 < t57);
                        if (t62) {
                            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t61 * 1));
                            gm_tqs5p4n2tq19v t64;
                            GM_ST(uint8_t, ((uint8_t *)&t64), t63);
                            ((uint8_t *)&t64)[1] = 1;
                            gm_l7 = t64;
                        } else {
                            gm_tqs5p4n2tq19v t65;
                            memset(&t65, 0, sizeof t65);
                            gm_l7 = t65;
                        }
                        gm_tqs5p4n2tq19v t66 = gm_l7;
                        gm_tqs5p4n2tq19v t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67), ((uint8_t)124ULL));
                        ((uint8_t *)&t67)[1] = 1;
                        uint8_t t68 = (gm_eqb44cb3cf1n(((uint8_t *)&t66), ((uint8_t *)&t67)));
                        if (!t68) {
                            goto gm_lb8;
                        }
                        void * t69 = (void *)((uint8_t *)&F.l4);
                        gm_b0_1 t70 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t69, ((uint8_t)124ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t71 = gm_l5;
                        uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)2ULL), &r72);
                        if (o73) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 344, 13);
                        uint64_t t74 = r72;
                        gm_l5 = t74;
                        goto gm_lb7;
                    }
gm_lb8:;
                    uint8_t t75 = gm_l6;
                    uint8_t t76 = ((t75 == ((uint8_t)124ULL)));
                    if (t76) {
                        void * t77 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                        gm_b16_8 t80 = gm_f_trim_ebi5drb(t79);
                        gm_b0_1 t81 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t77, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_trqfvmjtt4sij t82;
                        gm_f_list_uvfu1k1((void *)&t82, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t82;
                    } else {
                        void * t83 = (void *)((uint8_t *)&F.l4);
                        uint8_t t84 = gm_l6;
                        gm_b0_1 t85 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t83, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t86 = gm_l5;
                    uint64_t r87; bool o88 = __builtin_add_overflow(t86, ((uint64_t)1ULL), &r87);
                    if (o88) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 352, 13);
                    uint64_t t89 = r87;
                    gm_l5 = t89;
                }
gm_lb7:;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t90 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
    gm_b16_8 t93 = gm_f_trim_ebi5drb(t92);
    gm_b0_1 t94 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t90, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t95;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_cells_ud23es9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_cells_ud23es9 F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* t */
    uint64_t gm_l2; /* skip */
    uint64_t gm_l5; /* i */
    uint8_t gm_l6; /* c */
    GM_STACK_CHECK(&F, 729u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l7;
    gm_b16_8 t10 = gm_l0;
    gm_b16_8 t11 = gm_f_trim_ebi5drb(t10);
    gm_l1 = t11;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t12 = gm_l2;
            uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t14 = (t12 < t13);
            if (!t14) {
                goto gm_lb1;
            }
            void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t17 = gm_l2;
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t17 * 1));
            uint8_t t19 = ((t18 == ((uint8_t)124ULL)));
            if (!t19) {
                goto gm_lb1;
            }
            {
                uint64_t t20 = gm_l2;
                uint64_t r21; bool o22 = __builtin_add_overflow(t20, ((uint64_t)1ULL), &r21);
                if (o22) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 334, 45);
                uint64_t t23 = r21;
                gm_l2 = t23;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t24 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t26 = gm_l2;
    uint64_t t27 = (uintptr_t)t26;
    uint64_t t28 = (uintptr_t)t25;
    if (t27 > t28 || t28 > (uintptr_t)t25) gm_trap_slice(t27, t28, t25, gm_src8pvk8vd1qnr1, 335, 9);
    uint64_t t29 = ((uintptr_t)t25) - (uintptr_t)t26;
    gm_b16_8 t30;
    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t24 + (uintptr_t)t26 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
    gm_l1 = t30;
    gm_b16_8 t31 = gm_l1;
    gm_b16_8 t32;
    GM_ST(void *, (uint8_t *)&t32, (void *)(gm_s2u5posfkbgnq));
    GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
    uint8_t t33 = gm_f_ends_with_biriu5l(t31, t32);
    if (t33) {
        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint64_t x39 = t36;
        uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
        if (o38) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 336, 36);
        uint64_t t40 = r37;
        uint64_t t41 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t42 = (uintptr_t)t40;
        if (t41 > t42 || t42 > (uintptr_t)t35) gm_trap_slice(t41, t42, t35, gm_src8pvk8vd1qnr1, 336, 31);
        uint64_t t43 = ((uintptr_t)t40) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t44;
        GM_ST(void *, (uint8_t *)&t44, (void *)(((uint8_t *)t34 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(t43));
        gm_l1 = t44;
    }
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_epvducg_sso7d0d((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t45;
    }
    {
        gm_trqfvmjtt4sij t46;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t46;
    }
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l5;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb4;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t52 = gm_l5;
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)t50) + (uintptr_t)t52 * 1));
                gm_l6 = t53;
                {
                    {
                        uint8_t t54 = gm_l6;
                        uint8_t t55 = ((t54 == ((uint8_t)92ULL)));
                        if (!t55) {
                            goto gm_lb8;
                        }
                        void * t56 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t58 = gm_l5;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 342, 32);
                        uint64_t t61 = r59;
                        uint8_t t62 = (t61 < t57);
                        if (t62) {
                            uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t61 * 1));
                            gm_tqs5p4n2tq19v t64;
                            GM_ST(uint8_t, ((uint8_t *)&t64), t63);
                            ((uint8_t *)&t64)[1] = 1;
                            gm_l7 = t64;
                        } else {
                            gm_tqs5p4n2tq19v t65;
                            memset(&t65, 0, sizeof t65);
                            gm_l7 = t65;
                        }
                        gm_tqs5p4n2tq19v t66 = gm_l7;
                        gm_tqs5p4n2tq19v t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67), ((uint8_t)124ULL));
                        ((uint8_t *)&t67)[1] = 1;
                        uint8_t t68 = (gm_eqb44cb3cf1n(((uint8_t *)&t66), ((uint8_t *)&t67)));
                        if (!t68) {
                            goto gm_lb8;
                        }
                        void * t69 = (void *)((uint8_t *)&F.l4);
                        gm_b0_1 t70 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t69, ((uint8_t)124ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t71 = gm_l5;
                        uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)2ULL), &r72);
                        if (o73) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 344, 13);
                        uint64_t t74 = r72;
                        gm_l5 = t74;
                        goto gm_lb7;
                    }
gm_lb8:;
                    uint8_t t75 = gm_l6;
                    uint8_t t76 = ((t75 == ((uint8_t)124ULL)));
                    if (t76) {
                        void * t77 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                        gm_b16_8 t80 = gm_f_trim_ebi5drb(t79);
                        gm_b0_1 t81 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t77, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_trqfvmjtt4sij t82;
                        gm_f_list_uvfu1k1_sso7d0d((void *)&t82, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t82;
                    } else {
                        void * t83 = (void *)((uint8_t *)&F.l4);
                        uint8_t t84 = gm_l6;
                        gm_b0_1 t85 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t83, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint64_t t86 = gm_l5;
                    uint64_t r87; bool o88 = __builtin_add_overflow(t86, ((uint64_t)1ULL), &r87);
                    if (o88) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 352, 13);
                    uint64_t t89 = r87;
                    gm_l5 = t89;
                }
gm_lb7:;
            }
gm_lb6:;
        }
    }
gm_lb4:;
    void * t90 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&t91));
    gm_b16_8 t93 = gm_f_trim_ebi5drb(t92);
    gm_b0_1 t94 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t90, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t95;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_closing_run_kj0embu(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_closing_run_kj0embu F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* off */
    uint64_t gm_l4; /* start */
    uint64_t gm_l5; /* len */
    GM_STACK_CHECK_SHALLOW(&F, 387u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l6;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l2;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            {
                void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t10 = gm_l2;
                uint64_t t11 = ((uintptr_t)t9) - (uintptr_t)t10;
                gm_b16_8 t12;
                GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t8 + (uintptr_t)t10 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
                gm_tf5srh4mp4b3i t13 = gm_f_index_of_hdeg351(t12, ((uint8_t)96ULL));
                gm_l6 = t13;
                uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
                if (t14) {
                    uint64_t t15 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
                    gm_l3 = t15;
                } else {
                    gm_tf5srh4mp4b3i t16;
                    memset(&t16, 0, sizeof t16);
                    F.ret = t16;
                    goto gm_fret;
                }
                uint64_t t17 = gm_l2;
                uint64_t t18 = gm_l3;
                uint64_t r19; bool o20 = __builtin_add_overflow(t17, t18, &r19);
                if (o20) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 418, 18);
                uint64_t t21 = r19;
                gm_l4 = t21;
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t24 = gm_l4;
                uint64_t t25 = (uintptr_t)t24;
                uint64_t t26 = (uintptr_t)t23;
                if (t25 > t26 || t26 > (uintptr_t)t23) gm_trap_slice(t25, t26, t23, gm_src8pvk8vd1qnr1, 419, 29);
                uint64_t t27 = ((uintptr_t)t23) - (uintptr_t)t24;
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
                uint64_t t29 = gm_f_backtick_run_4nutone(t28);
                gm_l5 = t29;
                uint64_t t30 = gm_l5;
                uint64_t t31 = gm_l1;
                uint8_t t32 = ((t30 == t31));
                if (t32) {
                    uint64_t t33 = gm_l4;
                    gm_tf5srh4mp4b3i t34;
                    GM_ST(uint8_t, (uint8_t *)&t34 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t34 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t34 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t34), t33);
                    ((uint8_t *)&t34)[8] = 1;
                    F.ret = t34;
                    goto gm_fret;
                }
                uint64_t t35 = gm_l4;
                uint64_t t36 = gm_l5;
                uint64_t r37; bool o38 = __builtin_add_overflow(t35, t36, &r37);
                if (o38) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 421, 13);
                uint64_t t39 = r37;
                gm_l2 = t39;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t40;
    memset(&t40, 0, sizeof t40);
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_code_block_6uq0k78(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_code_block_6uq0k78 F;
    gm_b16_8 gm_l0; /* code */
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgh9e8ka5t0qj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_so514oj5nbhcu));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
    gm_b16_8 t7 = gm_f_join_e7fm1oo((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l1;
    gm_b0_1 t9 = gm_f_escape_into_fhlr21n((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l1;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sld7tlsq8opg9));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(14));
    gm_b0_1 t12 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t10, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_code_block_6uq0k78_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_code_block_6uq0k78 F;
    gm_b16_8 gm_l0; /* code */
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sgh9e8ka5t0qj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_so514oj5nbhcu));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
    gm_b16_8 t7 = gm_f_join_e7fm1oo_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l1;
    gm_b0_1 t9 = gm_f_escape_into_fhlr21n_sso7d0d((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t10 = gm_l1;
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sld7tlsq8opg9));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(14));
    gm_b0_1 t12 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t10, t11);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_code_span_vblredi(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_code_span_vblredi F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t10 = (t9 > ((uint64_t)2ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_b16_8 t11 = gm_l0;
            gm_b16_8 t12;
            GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s3p0rbs9hc3lg));
            GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(1));
            uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
            if (!t13) {
                goto gm_lb2;
            }
            gm_b16_8 t14 = gm_l0;
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s3p0rbs9hc3lg));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(1));
            uint8_t t16 = gm_f_ends_with_biriu5l(t14, t15);
            if (!t16) {
                goto gm_lb2;
            }
            gm_b16_8 t17 = gm_l0;
            gm_l1 = t17;
            gm_l2 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t18 = gm_l2;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint8_t t20 = (t18 < t19);
                    if (!t20) {
                        goto gm_lb3;
                    }
                    {
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                        uint64_t t23 = gm_l2;
                        {
                            {
                                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                                gm_l3 = t24;
                                uint8_t t25 = gm_l3;
                                uint8_t t26 = (!(t25 == ((uint8_t)32ULL)));
                                if (t26) {
                                    void * t27 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t x32 = t29;
                                    uint64_t r30 = (uint64_t)(x32 - ((uint64_t)1ULL)); bool o31 = r30 > x32;
                                    if (o31) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 431, 43);
                                    uint64_t t33 = r30;
                                    uint64_t t34 = (uintptr_t)((uint64_t)1ULL);
                                    uint64_t t35 = (uintptr_t)t33;
                                    if (t34 > t35 || t35 > (uintptr_t)t28) gm_trap_slice(t34, t35, t28, gm_src8pvk8vd1qnr1, 431, 38);
                                    uint64_t t36 = ((uintptr_t)t33) - (uintptr_t)((uint64_t)1ULL);
                                    gm_b16_8 t37;
                                    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t27 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
                                    F.ret = t37;
                                    goto gm_fret;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 430, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t38 = gm_l2;
                    uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
                    gm_l2 = t39;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t40 = gm_l0;
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_demote_headings_tf6iqtn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_demote_headings_tf6iqtn F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* by */
    uint8_t gm_l2; /* in_fence */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_b16_8 gm_l7; /* line */
    gm_b16_8 gm_l8; /* t */
    gm_tf1bjg81u0glv gm_l9; /* h */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 700u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf1bjg81u0glv gm_l12;
    gm_t8sds1gdern44 gm_l13;
    gm_l2 = ((uint8_t)0);
    gm_trqfvmjtt4sij t16;
    gm_f_list_uvfu1k1((void *)&t16, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t16;
    gm_b16_8 t17 = gm_l0;
    gm_b16_8 t18 = gm_f_lines_of_t8v251a((void *)NULL, cx, NULL, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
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
                uint64_t t23 = gm_l5;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t26 = gm_l5;
                gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t24) + (uintptr_t)t26 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l12 + 0), t23);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t27);
                {
                    {
                        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                        gm_l6 = t28;
                        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
                        gm_l7 = t29;
                        gm_b16_8 t30 = gm_l7;
                        gm_b16_8 t31 = gm_f_trim_start_lj2dhj3(t30);
                        gm_l8 = t31;
                        gm_b16_8 t32 = gm_l8;
                        gm_b16_8 t33;
                        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s7un5bnoqg548));
                        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(3));
                        uint8_t t34 = gm_f_starts_with_6vvt01e(t32, t33);
                        if (t34) {
                            uint8_t t35 = gm_l2;
                            uint8_t t36 = (uint8_t)!t35;
                            gm_l2 = t36;
                        }
                        uint64_t t37 = gm_l6;
                        uint8_t t38 = (t37 > ((uint64_t)0ULL));
                        if (t38) {
                            void * t39 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t40 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t39, ((uint8_t)10ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                {
                                    gm_b16_8 t41 = gm_l8;
                                    gm_f_heading_rm86g4d((void *)&gm_l13, t41);
                                }
                                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l13))[24] != 0);
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l13), 24);
                                }
                                {
                                    {
                                        uint8_t t43 = gm_l2;
                                        uint8_t t44 = (uint8_t)!t43;
                                        if (!t44) {
                                            goto gm_lb9;
                                        }
                                        gm_b16_8 t45 = gm_l7;
                                        uint8_t t46 = gm_f_is_indented_d6n8n8l(t45);
                                        uint8_t t47 = (uint8_t)!t46;
                                        if (!t47) {
                                            goto gm_lb9;
                                        }
                                        gm_l11 = ((uint64_t)0ULL);
                                        uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                                        uint64_t t49 = gm_l1;
                                        uint64_t r50; bool o51 = __builtin_add_overflow(t48, t49, &r50);
                                        if (o51) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 160, 30);
                                        uint64_t t52 = r50;
                                        uint64_t t53 = (t52 < ((uint64_t)6ULL) ? t52 : ((uint64_t)6ULL));
                                        gm_l10 = t53;
                                        {
                                            for (;;) {
                                                uint64_t t54 = gm_l11;
                                                uint64_t t55 = gm_l10;
                                                uint8_t t56 = (t54 < t55);
                                                if (!t56) {
                                                    goto gm_lb10;
                                                }
                                                {
                                                    {
                                                        {
                                                            void * t57 = (void *)((uint8_t *)&F.l3);
                                                            gm_b0_1 t58 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t57, ((uint8_t)35ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb14:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 160, 17);
                                                    }
gm_lb13:;
                                                }
gm_lb12:;
                                                uint64_t t59 = gm_l11;
                                                uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
                                                gm_l11 = t60;
                                            }
                                        }
gm_lb10:;
                                        void * t61 = (void *)((uint8_t *)&F.l3);
                                        gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                                        gm_tnpifv20irnph t63;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t62);
                                        gm_b0_1 t64 = gm_f_write_dqbiqk0((void *)NULL, cx, NULL, t61, t63);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t65 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t66 = gm_l7;
                        gm_b0_1 t67 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 154, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l5;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t69;
        }
    }
gm_lb1:;
    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_demote_headings_tf6iqtn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_demote_headings_tf6iqtn F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* by */
    uint8_t gm_l2; /* in_fence */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_b16_8 gm_l7; /* line */
    gm_b16_8 gm_l8; /* t */
    gm_tf1bjg81u0glv gm_l9; /* h */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    GM_STACK_CHECK(&F, 700u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf1bjg81u0glv gm_l12;
    gm_t8sds1gdern44 gm_l13;
    gm_l2 = ((uint8_t)0);
    gm_trqfvmjtt4sij t16;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t16;
    gm_b16_8 t17 = gm_l0;
    gm_b16_8 t18 = gm_f_lines_of_t8v251a_sso7d0d((void *)NULL, cx, NULL, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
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
                uint64_t t23 = gm_l5;
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t26 = gm_l5;
                gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)t24) + (uintptr_t)t26 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l12 + 0), t23);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t27);
                {
                    {
                        uint64_t t28 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
                        gm_l6 = t28;
                        gm_b16_8 t29 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
                        gm_l7 = t29;
                        gm_b16_8 t30 = gm_l7;
                        gm_b16_8 t31 = gm_f_trim_start_lj2dhj3(t30);
                        gm_l8 = t31;
                        gm_b16_8 t32 = gm_l8;
                        gm_b16_8 t33;
                        GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s7un5bnoqg548));
                        GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(3));
                        uint8_t t34 = gm_f_starts_with_6vvt01e(t32, t33);
                        if (t34) {
                            uint8_t t35 = gm_l2;
                            uint8_t t36 = (uint8_t)!t35;
                            gm_l2 = t36;
                        }
                        uint64_t t37 = gm_l6;
                        uint8_t t38 = (t37 > ((uint64_t)0ULL));
                        if (t38) {
                            void * t39 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t40 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t39, ((uint8_t)10ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                {
                                    gm_b16_8 t41 = gm_l8;
                                    gm_f_heading_rm86g4d((void *)&gm_l13, t41);
                                }
                                uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l13))[24] != 0);
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l13), 24);
                                }
                                {
                                    {
                                        uint8_t t43 = gm_l2;
                                        uint8_t t44 = (uint8_t)!t43;
                                        if (!t44) {
                                            goto gm_lb9;
                                        }
                                        gm_b16_8 t45 = gm_l7;
                                        uint8_t t46 = gm_f_is_indented_d6n8n8l(t45);
                                        uint8_t t47 = (uint8_t)!t46;
                                        if (!t47) {
                                            goto gm_lb9;
                                        }
                                        gm_l11 = ((uint64_t)0ULL);
                                        uint64_t t48 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                                        uint64_t t49 = gm_l1;
                                        uint64_t r50; bool o51 = __builtin_add_overflow(t48, t49, &r50);
                                        if (o51) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 160, 30);
                                        uint64_t t52 = r50;
                                        uint64_t t53 = (t52 < ((uint64_t)6ULL) ? t52 : ((uint64_t)6ULL));
                                        gm_l10 = t53;
                                        {
                                            for (;;) {
                                                uint64_t t54 = gm_l11;
                                                uint64_t t55 = gm_l10;
                                                uint8_t t56 = (t54 < t55);
                                                if (!t56) {
                                                    goto gm_lb10;
                                                }
                                                {
                                                    {
                                                        {
                                                            void * t57 = (void *)((uint8_t *)&F.l3);
                                                            gm_b0_1 t58 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t57, ((uint8_t)35ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb13;
                                                        }
gm_lb14:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 160, 17);
                                                    }
gm_lb13:;
                                                }
gm_lb12:;
                                                uint64_t t59 = gm_l11;
                                                uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
                                                gm_l11 = t60;
                                            }
                                        }
gm_lb10:;
                                        void * t61 = (void *)((uint8_t *)&F.l3);
                                        gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                                        gm_tnpifv20irnph t63;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t62);
                                        gm_b0_1 t64 = gm_f_write_dqbiqk0_sso7d0d((void *)NULL, cx, NULL, t61, t63);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb3;
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t65 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t66 = gm_l7;
                        gm_b0_1 t67 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 154, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t68 = gm_l5;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t69;
        }
    }
gm_lb1:;
    gm_b16_8 t70 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_emphasis_into_0e8guvs(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_emphasis_into_0e8guvs F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* c */
    uint64_t gm_l5; /* n */
    uint8_t gm_l6; /* opens */
    uint8_t gm_l7; /* d */
    gm_tf5srh4mp4b3i gm_l8; /* close */
    uint64_t gm_l9; /* j */
    GM_STACK_CHECK(&F, 1168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbqli5v4up09m gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    gm_tqs5p4n2tq19v gm_l12;
    uint8_t gm_l13;
    gm_b16_8 gm_l14;
    gm_b16_8 gm_l15;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l2;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t27 = gm_l2;
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t27 * 1));
                gm_l3 = t28;
                uint8_t t29 = gm_l3;
                uint8_t t30 = ((t29 == ((uint8_t)91ULL)));
                if (t30) {
                    {
                        {
                            {
                                gm_b16_8 t31 = gm_l0;
                                uint64_t t32 = gm_l2;
                                gm_f_link_ihkl4vd((void *)&gm_l10, t31, t32);
                            }
                            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l10))[40] != 0);
                            if (!t33) {
                                goto gm_lb5;
                            }
                            {
                                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l10), 40);
                            }
                            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
                            uint8_t t35 = gm_f_safe_url_bhj1jha(t34);
                            if (t35) {
                                void * t36 = gm_l1;
                                gm_b16_8 t37;
                                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_snk6krn32vlub));
                                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(9));
                                gm_b0_1 t38 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
                                void * t40 = gm_l1;
                                gm_b0_1 t41 = gm_f_escape_into_fhlr21n((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t42 = gm_l1;
                                gm_b16_8 t43;
                                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s2bjh3dbncrc8));
                                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                                gm_b0_1 t44 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                void * t46 = gm_l1;
                                gm_b0_1 t47 = gm_f_emphasis_into_0e8guvs((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t48 = gm_l1;
                                gm_b16_8 t49;
                                GM_ST(void *, (uint8_t *)&t49, (void *)(gm_skf4n3tc7nif9));
                                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(4));
                                gm_b0_1 t50 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t48, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t53 = gm_l2;
                                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                                uint64_t t55 = (uintptr_t)t53;
                                uint64_t t56 = (uintptr_t)t54;
                                if (t55 > t56 || t56 > (uintptr_t)t52) gm_trap_slice(t55, t56, t52, gm_src8pvk8vd1qnr1, 451, 33);
                                uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t53;
                                gm_b16_8 t58;
                                GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t51 + (uintptr_t)t53 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                                void * t59 = gm_l1;
                                gm_b0_1 t60 = gm_f_escape_into_fhlr21n((void *)NULL, cx, NULL, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                            gm_l2 = t61;
                            goto gm_lb3;
                        }
gm_lb5:;
                    }
gm_lb4:;
                }
                uint8_t t62 = gm_l3;
                uint8_t t63 = ((t62 == ((uint8_t)42ULL)));
                if (t63) {
                    gm_l5 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t64 = gm_l5;
                            uint8_t t65 = (t64 < ((uint64_t)3ULL));
                            if (!t65) {
                                goto gm_lb6;
                            }
                            uint64_t t66 = gm_l2;
                            uint64_t t67 = gm_l5;
                            uint64_t r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 459, 29);
                            uint64_t t70 = r68;
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t72 = (t70 < t71);
                            if (!t72) {
                                goto gm_lb6;
                            }
                            void * t73 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t75 = gm_l2;
                            uint64_t t76 = gm_l5;
                            uint64_t r77; bool o78 = __builtin_add_overflow(t75, t76, &r77);
                            if (o78) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 459, 49);
                            uint64_t t79 = r77;
                            if ((uintptr_t)t79 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t79, t74, gm_src8pvk8vd1qnr1, 459, 47);
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t79 * 1));
                            uint8_t t81 = ((t80 == ((uint8_t)42ULL)));
                            if (!t81) {
                                goto gm_lb6;
                            }
                            {
                                uint64_t t82 = gm_l5;
                                uint64_t r83; bool o84 = __builtin_add_overflow(t82, ((uint64_t)1ULL), &r83);
                                if (o84) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 459, 65);
                                uint64_t t85 = r83;
                                gm_l5 = t85;
                            }
gm_lb8:;
                        }
                    }
gm_lb6:;
                    gm_l6 = ((uint8_t)0);
                    {
                        {
                            void * t86 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t88 = gm_l2;
                            uint64_t t89 = gm_l5;
                            uint64_t r90; bool o91 = __builtin_add_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 461, 27);
                            uint64_t t92 = r90;
                            uint8_t t93 = (t92 < t87);
                            if (t93) {
                                uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t92 * 1));
                                gm_tqs5p4n2tq19v t95;
                                GM_ST(uint8_t, ((uint8_t *)&t95), t94);
                                ((uint8_t *)&t95)[1] = 1;
                                gm_l11 = t95;
                            } else {
                                gm_tqs5p4n2tq19v t96;
                                memset(&t96, 0, sizeof t96);
                                gm_l11 = t96;
                            }
                            gm_tqs5p4n2tq19v t97 = gm_l11;
                            gm_l12 = t97;
                            uint8_t t98 = (uint8_t)((((uint8_t *)&gm_l12))[1] != 0);
                            if (!t98) {
                                goto gm_lb10;
                            }
                            uint8_t t99 = GM_LD(uint8_t, ((uint8_t *)&gm_l12));
                            gm_l7 = t99;
                            gm_b16_8 t100 = gm_l0;
                            uint64_t t101 = gm_l2;
                            uint64_t t102 = gm_l5;
                            uint64_t r103; bool o104 = __builtin_add_overflow(t101, t102, &r103);
                            if (o104) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 461, 53);
                            uint64_t t105 = r103;
                            uint64_t t106 = gm_f_ws_at_dchgqis(t100, t105);
                            uint8_t t107 = ((t106 == ((uint64_t)0ULL)));
                            if (t107) {
                                uint8_t t108 = gm_l7;
                                uint8_t t109 = (!(t108 == ((uint8_t)42ULL)));
                                gm_l13 = t109;
                            } else {
                                gm_l13 = ((uint8_t)0);
                            }
                            uint8_t t110 = gm_l13;
                            gm_l6 = t110;
                            goto gm_lb9;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint8_t t111 = gm_l6;
                    if (t111) {
                        gm_b16_8 t112 = gm_l0;
                        uint64_t t113 = gm_l2;
                        uint64_t t114 = gm_l5;
                        uint64_t r115; bool o116 = __builtin_add_overflow(t113, t114, &r115);
                        if (o116) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 462, 55);
                        uint64_t t117 = r115;
                        uint64_t t118 = gm_l5;
                        gm_tf5srh4mp4b3i t119 = gm_f_find_close_fapfs1c(t112, t117, t118);
                        gm_l8 = t119;
                    } else {
                        gm_tf5srh4mp4b3i t120;
                        memset(&t120, 0, sizeof t120);
                        gm_l8 = t120;
                    }
                    {
                        {
                            uint8_t t121 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                            if (!t121) {
                                goto gm_lb12;
                            }
                            uint64_t t122 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                            gm_l9 = t122;
                            void * t123 = gm_l1;
                            {
                                {
                                    uint64_t t124 = gm_l5;
                                    uint8_t t125 = ((t124 == ((uint64_t)1ULL)));
                                    if (!t125) {
                                        goto gm_lb14;
                                    }
                                    gm_b16_8 t126;
                                    GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sj6g27066vk8v));
                                    GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(4));
                                    gm_l14 = t126;
                                    goto gm_lb13;
                                }
gm_lb14:;
                                {
                                    uint64_t t127 = gm_l5;
                                    uint8_t t128 = ((t127 == ((uint64_t)2ULL)));
                                    if (!t128) {
                                        goto gm_lb15;
                                    }
                                    gm_b16_8 t129;
                                    GM_ST(void *, (uint8_t *)&t129, (void *)(gm_s1hspsqta2g4h));
                                    GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(8));
                                    gm_l14 = t129;
                                    goto gm_lb13;
                                }
gm_lb15:;
                                {
                                    gm_b16_8 t130;
                                    GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s57qe8p5hq2v9));
                                    GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(12));
                                    gm_l14 = t130;
                                    goto gm_lb13;
                                }
gm_lb16:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 464, 28);
                            }
gm_lb13:;
                            gm_b16_8 t131 = gm_l14;
                            gm_b0_1 t132 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t123, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t133 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t135 = gm_l2;
                            uint64_t t136 = gm_l5;
                            uint64_t r137; bool o138 = __builtin_add_overflow(t135, t136, &r137);
                            if (o138) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 469, 33);
                            uint64_t t139 = r137;
                            uint64_t t140 = gm_l9;
                            uint64_t t141 = (uintptr_t)t139;
                            uint64_t t142 = (uintptr_t)t140;
                            if (t141 > t142 || t142 > (uintptr_t)t134) gm_trap_slice(t141, t142, t134, gm_src8pvk8vd1qnr1, 469, 31);
                            uint64_t t143 = ((uintptr_t)t140) - (uintptr_t)t139;
                            gm_b16_8 t144;
                            GM_ST(void *, (uint8_t *)&t144, (void *)(((uint8_t *)t133 + (uintptr_t)t139 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(t143));
                            void * t145 = gm_l1;
                            gm_b0_1 t146 = gm_f_emphasis_into_0e8guvs((void *)NULL, cx, NULL, t144, t145);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t147 = gm_l1;
                            {
                                {
                                    uint64_t t148 = gm_l5;
                                    uint8_t t149 = ((t148 == ((uint64_t)1ULL)));
                                    if (!t149) {
                                        goto gm_lb18;
                                    }
                                    gm_b16_8 t150;
                                    GM_ST(void *, (uint8_t *)&t150, (void *)(gm_ssnu9a3et1ilt));
                                    GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(5));
                                    gm_l15 = t150;
                                    goto gm_lb17;
                                }
gm_lb18:;
                                {
                                    uint64_t t151 = gm_l5;
                                    uint8_t t152 = ((t151 == ((uint64_t)2ULL)));
                                    if (!t152) {
                                        goto gm_lb19;
                                    }
                                    gm_b16_8 t153;
                                    GM_ST(void *, (uint8_t *)&t153, (void *)(gm_sr12ukrgmispo));
                                    GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(9));
                                    gm_l15 = t153;
                                    goto gm_lb17;
                                }
gm_lb19:;
                                {
                                    gm_b16_8 t154;
                                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_si6fvebhspqjd));
                                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(14));
                                    gm_l15 = t154;
                                    goto gm_lb17;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 470, 28);
                            }
gm_lb17:;
                            gm_b16_8 t155 = gm_l15;
                            gm_b0_1 t156 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t147, t155);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t157 = gm_l9;
                            uint64_t t158 = gm_l5;
                            uint64_t r159; bool o160 = __builtin_add_overflow(t157, t158, &r159);
                            if (o160) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 475, 21);
                            uint64_t t161 = r159;
                            gm_l2 = t161;
                            goto gm_lb11;
                        }
gm_lb12:;
                        void * t162 = gm_l1;
                        gm_b0_1 t163 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t162, ((uint8_t)42ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t164 = gm_l2;
                        uint64_t r165; bool o166 = __builtin_add_overflow(t164, ((uint64_t)1ULL), &r165);
                        if (o166) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 478, 17);
                        uint64_t t167 = r165;
                        gm_l2 = t167;
                    }
gm_lb11:;
                    goto gm_lb3;
                }
                void * t168 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t170 = gm_l2;
                uint64_t t171 = gm_l2;
                uint64_t r172; bool o173 = __builtin_add_overflow(t171, ((uint64_t)1ULL), &r172);
                if (o173) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 482, 26);
                uint64_t t174 = r172;
                uint64_t t175 = (uintptr_t)t170;
                uint64_t t176 = (uintptr_t)t174;
                if (t175 > t176 || t176 > (uintptr_t)t169) gm_trap_slice(t175, t176, t169, gm_src8pvk8vd1qnr1, 482, 21);
                uint64_t t177 = ((uintptr_t)t174) - (uintptr_t)t170;
                gm_b16_8 t178;
                GM_ST(void *, (uint8_t *)&t178, (void *)(((uint8_t *)t168 + (uintptr_t)t170 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(t177));
                void * t179 = gm_l1;
                gm_b0_1 t180 = gm_f_escape_into_fhlr21n((void *)NULL, cx, NULL, t178, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t181 = gm_l2;
                uint64_t r182; bool o183 = __builtin_add_overflow(t181, ((uint64_t)1ULL), &r182);
                if (o183) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 483, 9);
                uint64_t t184 = r182;
                gm_l2 = t184;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_emphasis_into_0e8guvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_emphasis_into_0e8guvs F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* c */
    uint64_t gm_l5; /* n */
    uint8_t gm_l6; /* opens */
    uint8_t gm_l7; /* d */
    gm_tf5srh4mp4b3i gm_l8; /* close */
    uint64_t gm_l9; /* j */
    GM_STACK_CHECK(&F, 1168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbqli5v4up09m gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    gm_tqs5p4n2tq19v gm_l12;
    uint8_t gm_l13;
    gm_b16_8 gm_l14;
    gm_b16_8 gm_l15;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t22 = gm_l2;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t24 = (t22 < t23);
            if (!t24) {
                goto gm_lb1;
            }
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t27 = gm_l2;
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t27 * 1));
                gm_l3 = t28;
                uint8_t t29 = gm_l3;
                uint8_t t30 = ((t29 == ((uint8_t)91ULL)));
                if (t30) {
                    {
                        {
                            {
                                gm_b16_8 t31 = gm_l0;
                                uint64_t t32 = gm_l2;
                                gm_f_link_ihkl4vd((void *)&gm_l10, t31, t32);
                            }
                            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l10))[40] != 0);
                            if (!t33) {
                                goto gm_lb5;
                            }
                            {
                                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l10), 40);
                            }
                            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
                            uint8_t t35 = gm_f_safe_url_bhj1jha(t34);
                            if (t35) {
                                void * t36 = gm_l1;
                                gm_b16_8 t37;
                                GM_ST(void *, (uint8_t *)&t37, (void *)(gm_snk6krn32vlub));
                                GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(9));
                                gm_b0_1 t38 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
                                void * t40 = gm_l1;
                                gm_b0_1 t41 = gm_f_escape_into_fhlr21n_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t42 = gm_l1;
                                gm_b16_8 t43;
                                GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s2bjh3dbncrc8));
                                GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(2));
                                gm_b0_1 t44 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t42, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                void * t46 = gm_l1;
                                gm_b0_1 t47 = gm_f_emphasis_into_0e8guvs_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t48 = gm_l1;
                                gm_b16_8 t49;
                                GM_ST(void *, (uint8_t *)&t49, (void *)(gm_skf4n3tc7nif9));
                                GM_ST(uintptr_t, (uint8_t *)&t49 + 8, (uintptr_t)(4));
                                gm_b0_1 t50 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t48, t49);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t53 = gm_l2;
                                uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                                uint64_t t55 = (uintptr_t)t53;
                                uint64_t t56 = (uintptr_t)t54;
                                if (t55 > t56 || t56 > (uintptr_t)t52) gm_trap_slice(t55, t56, t52, gm_src8pvk8vd1qnr1, 451, 33);
                                uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t53;
                                gm_b16_8 t58;
                                GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t51 + (uintptr_t)t53 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                                void * t59 = gm_l1;
                                gm_b0_1 t60 = gm_f_escape_into_fhlr21n_sso7d0d((void *)NULL, cx, NULL, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 32));
                            gm_l2 = t61;
                            goto gm_lb3;
                        }
gm_lb5:;
                    }
gm_lb4:;
                }
                uint8_t t62 = gm_l3;
                uint8_t t63 = ((t62 == ((uint8_t)42ULL)));
                if (t63) {
                    gm_l5 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t64 = gm_l5;
                            uint8_t t65 = (t64 < ((uint64_t)3ULL));
                            if (!t65) {
                                goto gm_lb6;
                            }
                            uint64_t t66 = gm_l2;
                            uint64_t t67 = gm_l5;
                            uint64_t r68; bool o69 = __builtin_add_overflow(t66, t67, &r68);
                            if (o69) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 459, 29);
                            uint64_t t70 = r68;
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t72 = (t70 < t71);
                            if (!t72) {
                                goto gm_lb6;
                            }
                            void * t73 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t75 = gm_l2;
                            uint64_t t76 = gm_l5;
                            uint64_t r77; bool o78 = __builtin_add_overflow(t75, t76, &r77);
                            if (o78) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 459, 49);
                            uint64_t t79 = r77;
                            if ((uintptr_t)t79 >= (uintptr_t)(t74)) gm_trap_index((uintptr_t)t79, t74, gm_src8pvk8vd1qnr1, 459, 47);
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t79 * 1));
                            uint8_t t81 = ((t80 == ((uint8_t)42ULL)));
                            if (!t81) {
                                goto gm_lb6;
                            }
                            {
                                uint64_t t82 = gm_l5;
                                uint64_t r83; bool o84 = __builtin_add_overflow(t82, ((uint64_t)1ULL), &r83);
                                if (o84) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 459, 65);
                                uint64_t t85 = r83;
                                gm_l5 = t85;
                            }
gm_lb8:;
                        }
                    }
gm_lb6:;
                    gm_l6 = ((uint8_t)0);
                    {
                        {
                            void * t86 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t88 = gm_l2;
                            uint64_t t89 = gm_l5;
                            uint64_t r90; bool o91 = __builtin_add_overflow(t88, t89, &r90);
                            if (o91) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 461, 27);
                            uint64_t t92 = r90;
                            uint8_t t93 = (t92 < t87);
                            if (t93) {
                                uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t92 * 1));
                                gm_tqs5p4n2tq19v t95;
                                GM_ST(uint8_t, ((uint8_t *)&t95), t94);
                                ((uint8_t *)&t95)[1] = 1;
                                gm_l11 = t95;
                            } else {
                                gm_tqs5p4n2tq19v t96;
                                memset(&t96, 0, sizeof t96);
                                gm_l11 = t96;
                            }
                            gm_tqs5p4n2tq19v t97 = gm_l11;
                            gm_l12 = t97;
                            uint8_t t98 = (uint8_t)((((uint8_t *)&gm_l12))[1] != 0);
                            if (!t98) {
                                goto gm_lb10;
                            }
                            uint8_t t99 = GM_LD(uint8_t, ((uint8_t *)&gm_l12));
                            gm_l7 = t99;
                            gm_b16_8 t100 = gm_l0;
                            uint64_t t101 = gm_l2;
                            uint64_t t102 = gm_l5;
                            uint64_t r103; bool o104 = __builtin_add_overflow(t101, t102, &r103);
                            if (o104) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 461, 53);
                            uint64_t t105 = r103;
                            uint64_t t106 = gm_f_ws_at_dchgqis(t100, t105);
                            uint8_t t107 = ((t106 == ((uint64_t)0ULL)));
                            if (t107) {
                                uint8_t t108 = gm_l7;
                                uint8_t t109 = (!(t108 == ((uint8_t)42ULL)));
                                gm_l13 = t109;
                            } else {
                                gm_l13 = ((uint8_t)0);
                            }
                            uint8_t t110 = gm_l13;
                            gm_l6 = t110;
                            goto gm_lb9;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    uint8_t t111 = gm_l6;
                    if (t111) {
                        gm_b16_8 t112 = gm_l0;
                        uint64_t t113 = gm_l2;
                        uint64_t t114 = gm_l5;
                        uint64_t r115; bool o116 = __builtin_add_overflow(t113, t114, &r115);
                        if (o116) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 462, 55);
                        uint64_t t117 = r115;
                        uint64_t t118 = gm_l5;
                        gm_tf5srh4mp4b3i t119 = gm_f_find_close_fapfs1c(t112, t117, t118);
                        gm_l8 = t119;
                    } else {
                        gm_tf5srh4mp4b3i t120;
                        memset(&t120, 0, sizeof t120);
                        gm_l8 = t120;
                    }
                    {
                        {
                            uint8_t t121 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                            if (!t121) {
                                goto gm_lb12;
                            }
                            uint64_t t122 = GM_LD(uint64_t, ((uint8_t *)&gm_l8));
                            gm_l9 = t122;
                            void * t123 = gm_l1;
                            {
                                {
                                    uint64_t t124 = gm_l5;
                                    uint8_t t125 = ((t124 == ((uint64_t)1ULL)));
                                    if (!t125) {
                                        goto gm_lb14;
                                    }
                                    gm_b16_8 t126;
                                    GM_ST(void *, (uint8_t *)&t126, (void *)(gm_sj6g27066vk8v));
                                    GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(4));
                                    gm_l14 = t126;
                                    goto gm_lb13;
                                }
gm_lb14:;
                                {
                                    uint64_t t127 = gm_l5;
                                    uint8_t t128 = ((t127 == ((uint64_t)2ULL)));
                                    if (!t128) {
                                        goto gm_lb15;
                                    }
                                    gm_b16_8 t129;
                                    GM_ST(void *, (uint8_t *)&t129, (void *)(gm_s1hspsqta2g4h));
                                    GM_ST(uintptr_t, (uint8_t *)&t129 + 8, (uintptr_t)(8));
                                    gm_l14 = t129;
                                    goto gm_lb13;
                                }
gm_lb15:;
                                {
                                    gm_b16_8 t130;
                                    GM_ST(void *, (uint8_t *)&t130, (void *)(gm_s57qe8p5hq2v9));
                                    GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(12));
                                    gm_l14 = t130;
                                    goto gm_lb13;
                                }
gm_lb16:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 464, 28);
                            }
gm_lb13:;
                            gm_b16_8 t131 = gm_l14;
                            gm_b0_1 t132 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t123, t131);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t133 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t135 = gm_l2;
                            uint64_t t136 = gm_l5;
                            uint64_t r137; bool o138 = __builtin_add_overflow(t135, t136, &r137);
                            if (o138) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 469, 33);
                            uint64_t t139 = r137;
                            uint64_t t140 = gm_l9;
                            uint64_t t141 = (uintptr_t)t139;
                            uint64_t t142 = (uintptr_t)t140;
                            if (t141 > t142 || t142 > (uintptr_t)t134) gm_trap_slice(t141, t142, t134, gm_src8pvk8vd1qnr1, 469, 31);
                            uint64_t t143 = ((uintptr_t)t140) - (uintptr_t)t139;
                            gm_b16_8 t144;
                            GM_ST(void *, (uint8_t *)&t144, (void *)(((uint8_t *)t133 + (uintptr_t)t139 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t144 + 8, (uintptr_t)(t143));
                            void * t145 = gm_l1;
                            gm_b0_1 t146 = gm_f_emphasis_into_0e8guvs_sso7d0d((void *)NULL, cx, NULL, t144, t145);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t147 = gm_l1;
                            {
                                {
                                    uint64_t t148 = gm_l5;
                                    uint8_t t149 = ((t148 == ((uint64_t)1ULL)));
                                    if (!t149) {
                                        goto gm_lb18;
                                    }
                                    gm_b16_8 t150;
                                    GM_ST(void *, (uint8_t *)&t150, (void *)(gm_ssnu9a3et1ilt));
                                    GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(5));
                                    gm_l15 = t150;
                                    goto gm_lb17;
                                }
gm_lb18:;
                                {
                                    uint64_t t151 = gm_l5;
                                    uint8_t t152 = ((t151 == ((uint64_t)2ULL)));
                                    if (!t152) {
                                        goto gm_lb19;
                                    }
                                    gm_b16_8 t153;
                                    GM_ST(void *, (uint8_t *)&t153, (void *)(gm_sr12ukrgmispo));
                                    GM_ST(uintptr_t, (uint8_t *)&t153 + 8, (uintptr_t)(9));
                                    gm_l15 = t153;
                                    goto gm_lb17;
                                }
gm_lb19:;
                                {
                                    gm_b16_8 t154;
                                    GM_ST(void *, (uint8_t *)&t154, (void *)(gm_si6fvebhspqjd));
                                    GM_ST(uintptr_t, (uint8_t *)&t154 + 8, (uintptr_t)(14));
                                    gm_l15 = t154;
                                    goto gm_lb17;
                                }
gm_lb20:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 470, 28);
                            }
gm_lb17:;
                            gm_b16_8 t155 = gm_l15;
                            gm_b0_1 t156 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t147, t155);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t157 = gm_l9;
                            uint64_t t158 = gm_l5;
                            uint64_t r159; bool o160 = __builtin_add_overflow(t157, t158, &r159);
                            if (o160) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 475, 21);
                            uint64_t t161 = r159;
                            gm_l2 = t161;
                            goto gm_lb11;
                        }
gm_lb12:;
                        void * t162 = gm_l1;
                        gm_b0_1 t163 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t162, ((uint8_t)42ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t164 = gm_l2;
                        uint64_t r165; bool o166 = __builtin_add_overflow(t164, ((uint64_t)1ULL), &r165);
                        if (o166) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 478, 17);
                        uint64_t t167 = r165;
                        gm_l2 = t167;
                    }
gm_lb11:;
                    goto gm_lb3;
                }
                void * t168 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t170 = gm_l2;
                uint64_t t171 = gm_l2;
                uint64_t r172; bool o173 = __builtin_add_overflow(t171, ((uint64_t)1ULL), &r172);
                if (o173) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 482, 26);
                uint64_t t174 = r172;
                uint64_t t175 = (uintptr_t)t170;
                uint64_t t176 = (uintptr_t)t174;
                if (t175 > t176 || t176 > (uintptr_t)t169) gm_trap_slice(t175, t176, t169, gm_src8pvk8vd1qnr1, 482, 21);
                uint64_t t177 = ((uintptr_t)t174) - (uintptr_t)t170;
                gm_b16_8 t178;
                GM_ST(void *, (uint8_t *)&t178, (void *)(((uint8_t *)t168 + (uintptr_t)t170 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t178 + 8, (uintptr_t)(t177));
                void * t179 = gm_l1;
                gm_b0_1 t180 = gm_f_escape_into_fhlr21n_sso7d0d((void *)NULL, cx, NULL, t178, t179);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t181 = gm_l2;
                uint64_t r182; bool o183 = __builtin_add_overflow(t181, ((uint64_t)1ULL), &r182);
                if (o183) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 483, 9);
                uint64_t t184 = r182;
                gm_l2 = t184;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_escape_into_fhlr21n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_escape_into_fhlr21n F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t14 = gm_l0;
    gm_l2 = t14;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t20 = gm_l3;
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        gm_l4 = t21;
                        {
                            {
                                uint8_t t22 = gm_l4;
                                uint8_t t23 = ((t22 == ((uint8_t)38ULL)));
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                void * t24 = gm_l1;
                                gm_b16_8 t25;
                                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_smlcnjfj6t3mc));
                                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(5));
                                gm_b0_1 t26 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t24, t25);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t27 = gm_l4;
                                uint8_t t28 = ((t27 == ((uint8_t)60ULL)));
                                if (!t28) {
                                    goto gm_lb8;
                                }
                                void * t29 = gm_l1;
                                gm_b16_8 t30;
                                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s6u6c6o8c4lg0));
                                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(4));
                                gm_b0_1 t31 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t32 = gm_l4;
                                uint8_t t33 = ((t32 == ((uint8_t)62ULL)));
                                if (!t33) {
                                    goto gm_lb9;
                                }
                                void * t34 = gm_l1;
                                gm_b16_8 t35;
                                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s57l2tgcfr4se));
                                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(4));
                                gm_b0_1 t36 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t34, t35);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t37 = gm_l4;
                                uint8_t t38 = ((t37 == ((uint8_t)34ULL)));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                void * t39 = gm_l1;
                                gm_b16_8 t40;
                                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s8mnqic20r702));
                                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(6));
                                gm_b0_1 t41 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t42 = gm_l4;
                                uint8_t t43 = ((t42 == ((uint8_t)39ULL)));
                                if (!t43) {
                                    goto gm_lb11;
                                }
                                void * t44 = gm_l1;
                                gm_b16_8 t45;
                                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_scobqq9qv6nnk));
                                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(5));
                                gm_b0_1 t46 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                void * t47 = gm_l1;
                                uint8_t t48 = gm_l4;
                                gm_b0_1 t49 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 14, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 13, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t50 = gm_l3;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t51;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_escape_into_fhlr21n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_escape_into_fhlr21n F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 262u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t14 = gm_l0;
    gm_l2 = t14;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t20 = gm_l3;
                {
                    {
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        gm_l4 = t21;
                        {
                            {
                                uint8_t t22 = gm_l4;
                                uint8_t t23 = ((t22 == ((uint8_t)38ULL)));
                                if (!t23) {
                                    goto gm_lb7;
                                }
                                void * t24 = gm_l1;
                                gm_b16_8 t25;
                                GM_ST(void *, (uint8_t *)&t25, (void *)(gm_smlcnjfj6t3mc));
                                GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(5));
                                gm_b0_1 t26 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t24, t25);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t27 = gm_l4;
                                uint8_t t28 = ((t27 == ((uint8_t)60ULL)));
                                if (!t28) {
                                    goto gm_lb8;
                                }
                                void * t29 = gm_l1;
                                gm_b16_8 t30;
                                GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s6u6c6o8c4lg0));
                                GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(4));
                                gm_b0_1 t31 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t32 = gm_l4;
                                uint8_t t33 = ((t32 == ((uint8_t)62ULL)));
                                if (!t33) {
                                    goto gm_lb9;
                                }
                                void * t34 = gm_l1;
                                gm_b16_8 t35;
                                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_s57l2tgcfr4se));
                                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(4));
                                gm_b0_1 t36 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t34, t35);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            {
                                uint8_t t37 = gm_l4;
                                uint8_t t38 = ((t37 == ((uint8_t)34ULL)));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                void * t39 = gm_l1;
                                gm_b16_8 t40;
                                GM_ST(void *, (uint8_t *)&t40, (void *)(gm_s8mnqic20r702));
                                GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(6));
                                gm_b0_1 t41 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t39, t40);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb10:;
                            {
                                uint8_t t42 = gm_l4;
                                uint8_t t43 = ((t42 == ((uint8_t)39ULL)));
                                if (!t43) {
                                    goto gm_lb11;
                                }
                                void * t44 = gm_l1;
                                gm_b16_8 t45;
                                GM_ST(void *, (uint8_t *)&t45, (void *)(gm_scobqq9qv6nnk));
                                GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(5));
                                gm_b0_1 t46 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t44, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                void * t47 = gm_l1;
                                uint8_t t48 = gm_l4;
                                gm_b0_1 t49 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 14, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 13, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t50 = gm_l3;
            uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t51;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_fence_hq2pe32(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fence_hq2pe32 F;
    gm_b16_8 gm_l0; /* content */
    uint64_t gm_l1; /* longest */
    uint64_t gm_l2; /* run */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 374u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l9;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    gm_b16_8 t12 = gm_l0;
    gm_l3 = t12;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l4;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t18 = gm_l4;
                {
                    {
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                        gm_l5 = t19;
                        uint8_t t20 = gm_l5;
                        uint8_t t21 = ((t20 == ((uint8_t)96ULL)));
                        if (t21) {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 129, 30);
                            uint64_t t25 = r23;
                            gm_l9 = t25;
                        } else {
                            gm_l9 = ((uint64_t)0ULL);
                        }
                        uint64_t t26 = gm_l9;
                        gm_l2 = t26;
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = gm_l2;
                        uint64_t t29 = (t27 > t28 ? t27 : t28);
                        gm_l1 = t29;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 128, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l4;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t31;
        }
    }
gm_lb1:;
    gm_trqfvmjtt4sij t32;
    gm_f_list_uvfu1k1((void *)&t32, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t32;
    gm_l8 = ((uint64_t)0ULL);
    uint64_t t33 = gm_l1;
    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
    if (o35) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 133, 18);
    uint64_t t36 = r34;
    uint64_t t37 = (t36 > ((uint64_t)3ULL) ? t36 : ((uint64_t)3ULL));
    gm_l7 = t37;
    {
        for (;;) {
            uint64_t t38 = gm_l8;
            uint64_t t39 = gm_l7;
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t41 = (void *)((uint8_t *)&F.l6);
                        gm_b0_1 t42 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t41, ((uint8_t)96ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 133, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t43 = gm_l8;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t44;
        }
    }
gm_lb6:;
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
    F.ret = t46;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_fence_hq2pe32_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_fence_hq2pe32 F;
    gm_b16_8 gm_l0; /* content */
    uint64_t gm_l1; /* longest */
    uint64_t gm_l2; /* run */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 374u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l9;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    gm_b16_8 t12 = gm_l0;
    gm_l3 = t12;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l4;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t18 = gm_l4;
                {
                    {
                        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
                        gm_l5 = t19;
                        uint8_t t20 = gm_l5;
                        uint8_t t21 = ((t20 == ((uint8_t)96ULL)));
                        if (t21) {
                            uint64_t t22 = gm_l2;
                            uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
                            if (o24) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 129, 30);
                            uint64_t t25 = r23;
                            gm_l9 = t25;
                        } else {
                            gm_l9 = ((uint64_t)0ULL);
                        }
                        uint64_t t26 = gm_l9;
                        gm_l2 = t26;
                        uint64_t t27 = gm_l1;
                        uint64_t t28 = gm_l2;
                        uint64_t t29 = (t27 > t28 ? t27 : t28);
                        gm_l1 = t29;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 128, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l4;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t31;
        }
    }
gm_lb1:;
    gm_trqfvmjtt4sij t32;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t32, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l6 = t32;
    gm_l8 = ((uint64_t)0ULL);
    uint64_t t33 = gm_l1;
    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
    if (o35) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 133, 18);
    uint64_t t36 = r34;
    uint64_t t37 = (t36 > ((uint64_t)3ULL) ? t36 : ((uint64_t)3ULL));
    gm_l7 = t37;
    {
        for (;;) {
            uint64_t t38 = gm_l8;
            uint64_t t39 = gm_l7;
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb6;
            }
            {
                {
                    {
                        void * t41 = (void *)((uint8_t *)&F.l6);
                        gm_b0_1 t42 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t41, ((uint8_t)96ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 133, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t43 = gm_l8;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t44;
        }
    }
gm_lb6:;
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
    F.ret = t46;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_close_fapfs1c(gm_b16_8 a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_find_close_fapfs1c F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* from */
    uint64_t gm_l2; /* n */
    uint64_t gm_l3; /* j */
    uint8_t gm_l4; /* stars */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 372u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l8;
    uint64_t t12 = gm_l1;
    gm_l3 = t12;
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = gm_l2;
            uint64_t r15; bool o16 = __builtin_add_overflow(t13, t14, &r15);
            if (o16) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 491, 11);
            uint64_t t17 = r15;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t19 = (t17 <= t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                gm_l4 = ((uint8_t)1);
                gm_l6 = ((uint64_t)0ULL);
                uint64_t t20 = gm_l2;
                gm_l5 = t20;
                {
                    for (;;) {
                        uint64_t t21 = gm_l6;
                        uint64_t t22 = gm_l5;
                        uint8_t t23 = (t21 < t22);
                        if (!t23) {
                            goto gm_lb4;
                        }
                        {
                            {
                                {
                                    uint64_t t24 = gm_l6;
                                    gm_l7 = t24;
                                    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t27 = gm_l3;
                                    uint64_t t28 = gm_l7;
                                    uint64_t r29; bool o30 = __builtin_add_overflow(t27, t28, &r29);
                                    if (o30) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 494, 18);
                                    uint64_t t31 = r29;
                                    if ((uintptr_t)t31 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t31, t26, gm_src8pvk8vd1qnr1, 494, 16);
                                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t31 * 1));
                                    uint8_t t33 = (!(t32 == ((uint8_t)42ULL)));
                                    if (t33) {
                                        gm_l4 = ((uint8_t)0);
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 493, 9);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t34 = gm_l6;
                        uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
                        gm_l6 = t35;
                    }
                }
gm_lb4:;
                {
                    {
                        uint8_t t36 = gm_l4;
                        if (!t36) {
                            goto gm_lb10;
                        }
                        gm_b16_8 t37 = gm_l0;
                        uint64_t t38 = gm_l3;
                        uint64_t t39 = gm_f_ws_before_jst10le(t37, t38);
                        uint8_t t40 = ((t39 == ((uint64_t)0ULL)));
                        if (!t40) {
                            goto gm_lb10;
                        }
                        void * t41 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t43 = gm_l3;
                        uint64_t t44 = gm_l2;
                        uint64_t r45; bool o46 = __builtin_add_overflow(t43, t44, &r45);
                        if (o46) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 496, 53);
                        uint64_t t47 = r45;
                        uint8_t t48 = (t47 < t42);
                        if (t48) {
                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t41) + (uintptr_t)t47 * 1));
                            gm_tqs5p4n2tq19v t50;
                            GM_ST(uint8_t, ((uint8_t *)&t50), t49);
                            ((uint8_t *)&t50)[1] = 1;
                            gm_l8 = t50;
                        } else {
                            gm_tqs5p4n2tq19v t51;
                            memset(&t51, 0, sizeof t51);
                            gm_l8 = t51;
                        }
                        gm_tqs5p4n2tq19v t52 = gm_l8;
                        gm_tqs5p4n2tq19v t53;
                        GM_ST(uint8_t, ((uint8_t *)&t53), ((uint8_t)42ULL));
                        ((uint8_t *)&t53)[1] = 1;
                        uint8_t t54 = (!gm_eqb44cb3cf1n(((uint8_t *)&t52), ((uint8_t *)&t53)));
                        if (!t54) {
                            goto gm_lb10;
                        }
                        uint64_t t55 = gm_l3;
                        gm_tf5srh4mp4b3i t56;
                        GM_ST(uint8_t, (uint8_t *)&t56 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t56 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t56 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t56), t55);
                        ((uint8_t *)&t56)[8] = 1;
                        F.ret = t56;
                        goto gm_fret;
                    }
gm_lb10:;
                }
gm_lb9:;
                uint64_t t57 = gm_l3;
                uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                if (o59) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 497, 9);
                uint64_t t60 = r58;
                gm_l3 = t60;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t61;
    memset(&t61, 0, sizeof t61);
    F.ret = t61;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_heading_rm86g4d(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_heading_rm86g4d F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l1; /* n */
    gm_b16_8 gm_l2; /* rest */
    GM_STACK_CHECK(&F, 304u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    gm_th2lqbo77pvsc gm_l4;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l1;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t10 = gm_l1;
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)t8) + (uintptr_t)t10 * 1));
            uint8_t t12 = ((t11 == ((uint8_t)35ULL)));
            if (!t12) {
                goto gm_lb1;
            }
            {
                uint64_t t13 = gm_l1;
                uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
                if (o15) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 251, 39);
                uint64_t t16 = r14;
                gm_l1 = t16;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t17 = gm_l1;
    uint8_t t18 = (t17 < ((uint64_t)1ULL));
    if (t18) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint64_t t19 = gm_l1;
        uint8_t t20 = (t19 > ((uint64_t)6ULL));
        gm_l3 = t20;
    }
    uint8_t t21 = gm_l3;
    if (t21) {
        memset(&(*(gm_t8sds1gdern44 *)gm_out), 0, sizeof (*(gm_t8sds1gdern44 *)gm_out));
        goto gm_fdone;
    }
    {
        void * t22 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t24 = gm_l1;
        uint64_t t25 = (uintptr_t)t24;
        uint64_t t26 = (uintptr_t)t23;
        if (t25 > t26 || t26 > (uintptr_t)t23) gm_trap_slice(t25, t26, t23, gm_src8pvk8vd1qnr1, 253, 30);
        uint64_t t27 = ((uintptr_t)t23) - (uintptr_t)t24;
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_s3p0rbs9hc3lg));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(1));
        gm_f_strip_prefix_b4949s8((void *)&gm_l4, t28, t29);
    }
    uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t30) {
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l2 = t31;
    } else {
        memset(&(*(gm_t8sds1gdern44 *)gm_out), 0, sizeof (*(gm_t8sds1gdern44 *)gm_out));
        goto gm_fdone;
    }
    {
        uint64_t t32 = gm_l1;
        gm_b16_8 t33 = gm_l2;
        gm_b16_8 t34 = gm_f_trim_ebi5drb(t33);
        gm_tf1bjg81u0glv t35;
        GM_ST(uint64_t, ((uint8_t *)&t35 + 0), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 8), t34);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8sds1gdern44 *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8sds1gdern44 *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8sds1gdern44 *)gm_out) + 28, 0);
        GM_ST(gm_tf1bjg81u0glv, ((uint8_t *)&(*(gm_t8sds1gdern44 *)gm_out)), t35);
        ((uint8_t *)&(*(gm_t8sds1gdern44 *)gm_out))[24] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t8sds1gdern44 gm_f_heading_rm86g4d_c(gm_b16_8 a0) { gm_t8sds1gdern44 gm_r; gm_f_heading_rm86g4d(&gm_r, a0); return gm_r; }
__attribute__((aligned(4))) gm_b0_1 gm_f_inline_into_arphbtu(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_inline_into_arphbtu F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    uint64_t gm_l2; /* plain_from */
    uint64_t gm_l3; /* pos */
    uint64_t gm_l4; /* off */
    uint64_t gm_l5; /* start */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* after */
    uint64_t gm_l8; /* len */
    GM_STACK_CHECK(&F, 787u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t7 = gm_l3;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t9 = (t7 < t8);
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t12 = gm_l3;
                uint64_t t13 = ((uintptr_t)t11) - (uintptr_t)t12;
                gm_b16_8 t14;
                GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t10 + (uintptr_t)t12 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
                gm_tf5srh4mp4b3i t15 = gm_f_index_of_hdeg351(t14, ((uint8_t)96ULL));
                gm_l9 = t15;
                uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                if (t16) {
                    uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                    gm_l4 = t17;
                } else {
                    goto gm_lb1;
                }
                uint64_t t18 = gm_l3;
                uint64_t t19 = gm_l4;
                uint64_t r20; bool o21 = __builtin_add_overflow(t18, t19, &r20);
                if (o21) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 388, 18);
                uint64_t t22 = r20;
                gm_l5 = t22;
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t25 = gm_l5;
                uint64_t t26 = (uintptr_t)t25;
                uint64_t t27 = (uintptr_t)t24;
                if (t26 > t27 || t27 > (uintptr_t)t24) gm_trap_slice(t26, t27, t24, gm_src8pvk8vd1qnr1, 389, 27);
                uint64_t t28 = ((uintptr_t)t24) - (uintptr_t)t25;
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t23 + (uintptr_t)t25 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
                uint64_t t30 = gm_f_backtick_run_4nutone(t29);
                gm_l6 = t30;
                uint64_t t31 = gm_l5;
                uint64_t t32 = gm_l6;
                uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
                if (o34) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 390, 18);
                uint64_t t35 = r33;
                gm_l7 = t35;
                {
                    {
                        void * t36 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t38 = gm_l7;
                        uint64_t t39 = (uintptr_t)t38;
                        uint64_t t40 = (uintptr_t)t37;
                        if (t39 > t40 || t40 > (uintptr_t)t37) gm_trap_slice(t39, t40, t37, gm_src8pvk8vd1qnr1, 391, 31);
                        uint64_t t41 = ((uintptr_t)t37) - (uintptr_t)t38;
                        gm_b16_8 t42;
                        GM_ST(void *, (uint8_t *)&t42, (void *)(((uint8_t *)t36 + (uintptr_t)t38 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(t41));
                        uint64_t t43 = gm_l6;
                        gm_tf5srh4mp4b3i t44 = gm_f_closing_run_kj0embu(t42, t43);
                        gm_l10 = t44;
                        uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                        if (!t45) {
                            goto gm_lb5;
                        }
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l8 = t46;
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t49 = gm_l2;
                        uint64_t t50 = gm_l5;
                        uint64_t t51 = (uintptr_t)t49;
                        uint64_t t52 = (uintptr_t)t50;
                        if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_src8pvk8vd1qnr1, 392, 27);
                        uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                        void * t55 = gm_l1;
                        gm_b0_1 t56 = gm_f_emphasis_into_0e8guvs((void *)NULL, cx, NULL, t54, t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t57 = gm_l1;
                        gm_b16_8 t58;
                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s7eippa38tft8));
                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(6));
                        gm_b0_1 t59 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t57, t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t60 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t62 = gm_l7;
                        uint64_t t63 = gm_l7;
                        uint64_t t64 = gm_l8;
                        uint64_t r65; bool o66 = __builtin_add_overflow(t63, t64, &r65);
                        if (o66) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 394, 44);
                        uint64_t t67 = r65;
                        uint64_t t68 = (uintptr_t)t62;
                        uint64_t t69 = (uintptr_t)t67;
                        if (t68 > t69 || t69 > (uintptr_t)t61) gm_trap_slice(t68, t69, t61, gm_src8pvk8vd1qnr1, 394, 35);
                        uint64_t t70 = ((uintptr_t)t67) - (uintptr_t)t62;
                        gm_b16_8 t71;
                        GM_ST(void *, (uint8_t *)&t71, (void *)(((uint8_t *)t60 + (uintptr_t)t62 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(t70));
                        gm_b16_8 t72 = gm_f_code_span_vblredi(t71);
                        void * t73 = gm_l1;
                        gm_b0_1 t74 = gm_f_escape_into_fhlr21n((void *)NULL, cx, NULL, t72, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t75 = gm_l1;
                        gm_b16_8 t76;
                        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_skh4rkm9k1elb));
                        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(7));
                        gm_b0_1 t77 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t75, t76);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t78 = gm_l7;
                        uint64_t t79 = gm_l8;
                        uint64_t r80; bool o81 = __builtin_add_overflow(t78, t79, &r80);
                        if (o81) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 396, 26);
                        uint64_t t82 = r80;
                        uint64_t t83 = gm_l6;
                        uint64_t r84; bool o85 = __builtin_add_overflow(t82, t83, &r84);
                        if (o85) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 396, 26);
                        uint64_t t86 = r84;
                        gm_l2 = t86;
                        uint64_t t87 = gm_l2;
                        gm_l3 = t87;
                        goto gm_lb4;
                    }
gm_lb5:;
                    uint64_t t88 = gm_l7;
                    gm_l3 = t88;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t91 = gm_l2;
    uint64_t t92 = (uintptr_t)t91;
    uint64_t t93 = (uintptr_t)t90;
    if (t92 > t93 || t93 > (uintptr_t)t90) gm_trap_slice(t92, t93, t90, gm_src8pvk8vd1qnr1, 403, 19);
    uint64_t t94 = ((uintptr_t)t90) - (uintptr_t)t91;
    gm_b16_8 t95;
    GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t89 + (uintptr_t)t91 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
    void * t96 = gm_l1;
    gm_b0_1 t97 = gm_f_emphasis_into_0e8guvs((void *)NULL, cx, NULL, t95, t96);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_inline_into_arphbtu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_inline_into_arphbtu F;
    gm_b16_8 gm_l0; /* s */
    void * gm_l1; /* out */
    uint64_t gm_l2; /* plain_from */
    uint64_t gm_l3; /* pos */
    uint64_t gm_l4; /* off */
    uint64_t gm_l5; /* start */
    uint64_t gm_l6; /* n */
    uint64_t gm_l7; /* after */
    uint64_t gm_l8; /* len */
    GM_STACK_CHECK(&F, 787u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t7 = gm_l3;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t9 = (t7 < t8);
            if (!t9) {
                goto gm_lb1;
            }
            {
                void * t10 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t12 = gm_l3;
                uint64_t t13 = ((uintptr_t)t11) - (uintptr_t)t12;
                gm_b16_8 t14;
                GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t10 + (uintptr_t)t12 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
                gm_tf5srh4mp4b3i t15 = gm_f_index_of_hdeg351(t14, ((uint8_t)96ULL));
                gm_l9 = t15;
                uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                if (t16) {
                    uint64_t t17 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                    gm_l4 = t17;
                } else {
                    goto gm_lb1;
                }
                uint64_t t18 = gm_l3;
                uint64_t t19 = gm_l4;
                uint64_t r20; bool o21 = __builtin_add_overflow(t18, t19, &r20);
                if (o21) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 388, 18);
                uint64_t t22 = r20;
                gm_l5 = t22;
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t25 = gm_l5;
                uint64_t t26 = (uintptr_t)t25;
                uint64_t t27 = (uintptr_t)t24;
                if (t26 > t27 || t27 > (uintptr_t)t24) gm_trap_slice(t26, t27, t24, gm_src8pvk8vd1qnr1, 389, 27);
                uint64_t t28 = ((uintptr_t)t24) - (uintptr_t)t25;
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t23 + (uintptr_t)t25 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
                uint64_t t30 = gm_f_backtick_run_4nutone(t29);
                gm_l6 = t30;
                uint64_t t31 = gm_l5;
                uint64_t t32 = gm_l6;
                uint64_t r33; bool o34 = __builtin_add_overflow(t31, t32, &r33);
                if (o34) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 390, 18);
                uint64_t t35 = r33;
                gm_l7 = t35;
                {
                    {
                        void * t36 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t38 = gm_l7;
                        uint64_t t39 = (uintptr_t)t38;
                        uint64_t t40 = (uintptr_t)t37;
                        if (t39 > t40 || t40 > (uintptr_t)t37) gm_trap_slice(t39, t40, t37, gm_src8pvk8vd1qnr1, 391, 31);
                        uint64_t t41 = ((uintptr_t)t37) - (uintptr_t)t38;
                        gm_b16_8 t42;
                        GM_ST(void *, (uint8_t *)&t42, (void *)(((uint8_t *)t36 + (uintptr_t)t38 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(t41));
                        uint64_t t43 = gm_l6;
                        gm_tf5srh4mp4b3i t44 = gm_f_closing_run_kj0embu(t42, t43);
                        gm_l10 = t44;
                        uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                        if (!t45) {
                            goto gm_lb5;
                        }
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                        gm_l8 = t46;
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t49 = gm_l2;
                        uint64_t t50 = gm_l5;
                        uint64_t t51 = (uintptr_t)t49;
                        uint64_t t52 = (uintptr_t)t50;
                        if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_src8pvk8vd1qnr1, 392, 27);
                        uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
                        gm_b16_8 t54;
                        GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                        void * t55 = gm_l1;
                        gm_b0_1 t56 = gm_f_emphasis_into_0e8guvs_sso7d0d((void *)NULL, cx, NULL, t54, t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t57 = gm_l1;
                        gm_b16_8 t58;
                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_s7eippa38tft8));
                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(6));
                        gm_b0_1 t59 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t57, t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t60 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t62 = gm_l7;
                        uint64_t t63 = gm_l7;
                        uint64_t t64 = gm_l8;
                        uint64_t r65; bool o66 = __builtin_add_overflow(t63, t64, &r65);
                        if (o66) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 394, 44);
                        uint64_t t67 = r65;
                        uint64_t t68 = (uintptr_t)t62;
                        uint64_t t69 = (uintptr_t)t67;
                        if (t68 > t69 || t69 > (uintptr_t)t61) gm_trap_slice(t68, t69, t61, gm_src8pvk8vd1qnr1, 394, 35);
                        uint64_t t70 = ((uintptr_t)t67) - (uintptr_t)t62;
                        gm_b16_8 t71;
                        GM_ST(void *, (uint8_t *)&t71, (void *)(((uint8_t *)t60 + (uintptr_t)t62 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(t70));
                        gm_b16_8 t72 = gm_f_code_span_vblredi(t71);
                        void * t73 = gm_l1;
                        gm_b0_1 t74 = gm_f_escape_into_fhlr21n_sso7d0d((void *)NULL, cx, NULL, t72, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t75 = gm_l1;
                        gm_b16_8 t76;
                        GM_ST(void *, (uint8_t *)&t76, (void *)(gm_skh4rkm9k1elb));
                        GM_ST(uintptr_t, (uint8_t *)&t76 + 8, (uintptr_t)(7));
                        gm_b0_1 t77 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t75, t76);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t78 = gm_l7;
                        uint64_t t79 = gm_l8;
                        uint64_t r80; bool o81 = __builtin_add_overflow(t78, t79, &r80);
                        if (o81) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 396, 26);
                        uint64_t t82 = r80;
                        uint64_t t83 = gm_l6;
                        uint64_t r84; bool o85 = __builtin_add_overflow(t82, t83, &r84);
                        if (o85) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 396, 26);
                        uint64_t t86 = r84;
                        gm_l2 = t86;
                        uint64_t t87 = gm_l2;
                        gm_l3 = t87;
                        goto gm_lb4;
                    }
gm_lb5:;
                    uint64_t t88 = gm_l7;
                    gm_l3 = t88;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t91 = gm_l2;
    uint64_t t92 = (uintptr_t)t91;
    uint64_t t93 = (uintptr_t)t90;
    if (t92 > t93 || t93 > (uintptr_t)t90) gm_trap_slice(t92, t93, t90, gm_src8pvk8vd1qnr1, 403, 19);
    uint64_t t94 = ((uintptr_t)t90) - (uintptr_t)t91;
    gm_b16_8 t95;
    GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t89 + (uintptr_t)t91 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
    void * t96 = gm_l1;
    gm_b0_1 t97 = gm_f_emphasis_into_0e8guvs_sso7d0d((void *)NULL, cx, NULL, t95, t96);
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
extern __attribute__((aligned(4))) uint8_t gm_f_is_indented_d6n8n8l(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_table_rule_9r0ibck(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_table_rule_9r0ibck F;
    gm_b16_8 gm_l0; /* l */
    gm_b16_8 gm_l1; /* t */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 206u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8 = gm_f_trim_ebi5drb(t7);
    gm_l1 = t8;
    gm_b16_8 t9 = gm_l1;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_s2u5posfkbgnq));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(1));
    uint8_t t11 = gm_f_starts_with_6vvt01e(t9, t10);
    uint8_t t12 = (uint8_t)!t11;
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
                        gm_t2abnvcnt53ot t22;
                        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)124ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t22 + 1), ((uint8_t)45ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t22 + 2), ((uint8_t)58ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t22 + 3), ((uint8_t)32ULL));
                        uint8_t t23 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t22) + 0, ((uint8_t *)&t21))) t23 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t22) + 1, ((uint8_t *)&t21))) t23 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t22) + 2, ((uint8_t *)&t21))) t23 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t22) + 3, ((uint8_t *)&t21))) t23 = 1;
                        uint8_t t24 = (uint8_t)(!t23);
                        if (t24) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 269, 5);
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
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_item_marker_kvo4318(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_item_marker_kvo4318 F;
    gm_b16_8 gm_l0; /* t */
    uint64_t gm_l1; /* digits */
    uint8_t gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 295u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    uint8_t gm_l4;
    gm_b16_8 t7 = gm_l0;
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sc4daeflaltnv));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(2));
    uint8_t t9 = gm_f_starts_with_6vvt01e(t7, t8);
    if (t9) {
        gm_l3 = ((uint8_t)1);
    } else {
        gm_b16_8 t10 = gm_l0;
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sj2pdhqdnnh86));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(2));
        uint8_t t12 = gm_f_starts_with_6vvt01e(t10, t11);
        gm_l3 = t12;
    }
    uint8_t t13 = gm_l3;
    if (t13) {
        gm_tf5srh4mp4b3i t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t14 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t14 + 0), ((uint64_t)2ULL));
        GM_ST(uint8_t, ((uint8_t *)&t14 + 8), ((uint8_t)0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 20, 0);
        GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out)), t14);
        ((uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l1;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t20 = gm_l1;
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
            gm_l2 = t21;
            uint8_t t22 = gm_l2;
            uint8_t t23 = (((uint8_t)48ULL) <= t22);
            if (t23) {
                uint8_t t24 = gm_l2;
                uint8_t t25 = (t24 <= ((uint8_t)57ULL));
                gm_l4 = t25;
            } else {
                gm_l4 = ((uint8_t)0);
            }
            uint8_t t26 = gm_l4;
            if (!t26) {
                goto gm_lb1;
            }
            {
                uint64_t t27 = gm_l1;
                uint64_t r28; bool o29 = __builtin_add_overflow(t27, ((uint64_t)1ULL), &r28);
                if (o29) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 261, 55);
                uint64_t t30 = r28;
                gm_l1 = t30;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            uint64_t t31 = gm_l1;
            uint8_t t32 = (t31 > ((uint64_t)0ULL));
            if (!t32) {
                goto gm_lb5;
            }
            void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t35 = gm_l1;
            uint64_t t36 = (uintptr_t)t35;
            uint64_t t37 = (uintptr_t)t34;
            if (t36 > t37 || t37 > (uintptr_t)t34) gm_trap_slice(t36, t37, t34, gm_src8pvk8vd1qnr1, 262, 23);
            uint64_t t38 = ((uintptr_t)t34) - (uintptr_t)t35;
            gm_b16_8 t39;
            GM_ST(void *, (uint8_t *)&t39, (void *)(((uint8_t *)t33 + (uintptr_t)t35 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(t38));
            gm_b16_8 t40;
            GM_ST(void *, (uint8_t *)&t40, (void *)(gm_senose3qe4tvp));
            GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(2));
            uint8_t t41 = gm_f_starts_with_6vvt01e(t39, t40);
            if (!t41) {
                goto gm_lb5;
            }
            uint64_t t42 = gm_l1;
            uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)2ULL), &r43);
            if (o44) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 262, 68);
            uint64_t t45 = r43;
            gm_tf5srh4mp4b3i t46;
            GM_ST(uint8_t, (uint8_t *)&t46 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t46 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t46 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t46 + 0), t45);
            GM_ST(uint8_t, ((uint8_t *)&t46 + 8), ((uint8_t)1));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out) + 20, 0);
            GM_ST(gm_tf5srh4mp4b3i, ((uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out)), t46);
            ((uint8_t *)&(*(gm_th3eueiipivq6 *)gm_out))[16] = 1;
            goto gm_fdone;
        }
gm_lb5:;
    }
gm_lb4:;
    memset(&(*(gm_th3eueiipivq6 *)gm_out), 0, sizeof (*(gm_th3eueiipivq6 *)gm_out));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_th3eueiipivq6 gm_f_item_marker_kvo4318_c(gm_b16_8 a0) { gm_th3eueiipivq6 gm_r; gm_f_item_marker_kvo4318(&gm_r, a0); return gm_r; }
extern __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_join_e7fm1oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lines_of_t8v251a(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_of_t8v251a F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* end */
    uint64_t gm_l4; /* line_end */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t10;
    gm_f_list_epvducg((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t10;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l2;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l2;
                gm_l3 = t14;
                {
                    for (;;) {
                        uint64_t t15 = gm_l3;
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t17 = (t15 < t16);
                        if (!t17) {
                            goto gm_lb4;
                        }
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t20 = gm_l3;
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        uint8_t t22 = (!(t21 == ((uint8_t)10ULL)));
                        if (!t22) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t23 = gm_l3;
                            uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
                            if (o25) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 32, 58);
                            uint64_t t26 = r24;
                            gm_l3 = t26;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t27 = gm_l3;
                gm_l4 = t27;
                {
                    {
                        uint64_t t28 = gm_l3;
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t30 = (t28 < t29);
                        if (!t30) {
                            goto gm_lb8;
                        }
                        uint64_t t31 = gm_l4;
                        uint64_t t32 = gm_l2;
                        uint8_t t33 = (t31 > t32);
                        if (!t33) {
                            goto gm_lb8;
                        }
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t36 = gm_l4;
                        uint64_t x39 = t36;
                        uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
                        if (o38) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 34, 57);
                        uint64_t t40 = r37;
                        if ((uintptr_t)t40 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t40, t35, gm_src8pvk8vd1qnr1, 34, 52);
                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t40 * 1));
                        uint8_t t42 = ((t41 == ((uint8_t)13ULL)));
                        if (!t42) {
                            goto gm_lb8;
                        }
                        uint64_t t43 = gm_l4;
                        uint64_t x46 = t43;
                        uint64_t r44 = (uint64_t)(x46 - ((uint64_t)1ULL)); bool o45 = r44 > x46;
                        if (o45) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 34, 81);
                        uint64_t t47 = r44;
                        gm_l4 = t47;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t48 = (void *)((uint8_t *)&F.l1);
                void * t49 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t51 = gm_l2;
                uint64_t t52 = gm_l4;
                uint64_t t53 = (uintptr_t)t51;
                uint64_t t54 = (uintptr_t)t52;
                if (t53 > t54 || t54 > (uintptr_t)t50) gm_trap_slice(t53, t54, t50, gm_src8pvk8vd1qnr1, 35, 18);
                uint64_t t55 = ((uintptr_t)t52) - (uintptr_t)t51;
                gm_b16_8 t56;
                GM_ST(void *, (uint8_t *)&t56, (void *)(((uint8_t *)t49 + (uintptr_t)t51 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(t55));
                gm_b0_1 t57 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t48, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t58 = gm_l3;
                uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                if (o60) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 36, 17);
                uint64_t t61 = r59;
                gm_l2 = t61;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t62;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lines_of_t8v251a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_lines_of_t8v251a F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* end */
    uint64_t gm_l4; /* line_end */
    GM_STACK_CHECK(&F, 400u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t10;
    gm_f_list_epvducg_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t10;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l2;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l2;
                gm_l3 = t14;
                {
                    for (;;) {
                        uint64_t t15 = gm_l3;
                        uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t17 = (t15 < t16);
                        if (!t17) {
                            goto gm_lb4;
                        }
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t20 = gm_l3;
                        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                        uint8_t t22 = (!(t21 == ((uint8_t)10ULL)));
                        if (!t22) {
                            goto gm_lb4;
                        }
                        {
                            uint64_t t23 = gm_l3;
                            uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
                            if (o25) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 32, 58);
                            uint64_t t26 = r24;
                            gm_l3 = t26;
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                uint64_t t27 = gm_l3;
                gm_l4 = t27;
                {
                    {
                        uint64_t t28 = gm_l3;
                        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t30 = (t28 < t29);
                        if (!t30) {
                            goto gm_lb8;
                        }
                        uint64_t t31 = gm_l4;
                        uint64_t t32 = gm_l2;
                        uint8_t t33 = (t31 > t32);
                        if (!t33) {
                            goto gm_lb8;
                        }
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t36 = gm_l4;
                        uint64_t x39 = t36;
                        uint64_t r37 = (uint64_t)(x39 - ((uint64_t)1ULL)); bool o38 = r37 > x39;
                        if (o38) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 34, 57);
                        uint64_t t40 = r37;
                        if ((uintptr_t)t40 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t40, t35, gm_src8pvk8vd1qnr1, 34, 52);
                        uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t40 * 1));
                        uint8_t t42 = ((t41 == ((uint8_t)13ULL)));
                        if (!t42) {
                            goto gm_lb8;
                        }
                        uint64_t t43 = gm_l4;
                        uint64_t x46 = t43;
                        uint64_t r44 = (uint64_t)(x46 - ((uint64_t)1ULL)); bool o45 = r44 > x46;
                        if (o45) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 34, 81);
                        uint64_t t47 = r44;
                        gm_l4 = t47;
                        goto gm_lb7;
                    }
gm_lb8:;
                }
gm_lb7:;
                void * t48 = (void *)((uint8_t *)&F.l1);
                void * t49 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t51 = gm_l2;
                uint64_t t52 = gm_l4;
                uint64_t t53 = (uintptr_t)t51;
                uint64_t t54 = (uintptr_t)t52;
                if (t53 > t54 || t54 > (uintptr_t)t50) gm_trap_slice(t53, t54, t50, gm_src8pvk8vd1qnr1, 35, 18);
                uint64_t t55 = ((uintptr_t)t52) - (uintptr_t)t51;
                gm_b16_8 t56;
                GM_ST(void *, (uint8_t *)&t56, (void *)(((uint8_t *)t49 + (uintptr_t)t51 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(t55));
                gm_b0_1 t57 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t48, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t58 = gm_l3;
                uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                if (o60) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 36, 17);
                uint64_t t61 = r59;
                gm_l2 = t61;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    F.ret = t62;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_link_ihkl4vd(void *gm_out, gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_link_ihkl4vd F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* close */
    uint64_t gm_l3; /* end */
    gm_b16_8 gm_l4; /* url */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 745u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    uint64_t gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_add_overflow(t7, ((uint64_t)1ULL), &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 504, 14);
    uint64_t t10 = r8;
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = gm_l1;
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 504, 25);
    uint64_t t16 = r14;
    uint64_t t17 = (uintptr_t)t16;
    uint64_t t18 = (uintptr_t)t12;
    if (t17 > t18 || t18 > (uintptr_t)t12) gm_trap_slice(t17, t18, t12, gm_src8pvk8vd1qnr1, 504, 23);
    uint64_t t19 = ((uintptr_t)t12) - (uintptr_t)t16;
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(((uint8_t *)t11 + (uintptr_t)t16 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(t19));
    gm_tf5srh4mp4b3i t21 = gm_f_index_of_hdeg351(t20, ((uint8_t)93ULL));
    gm_l9 = t21;
    uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
    if (t22) {
        uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
        gm_l8 = t23;
    } else {
        memset(&(*(gm_tbqli5v4up09m *)gm_out), 0, sizeof (*(gm_tbqli5v4up09m *)gm_out));
        goto gm_fdone;
    }
    uint64_t t24 = gm_l8;
    uint64_t r25; bool o26 = __builtin_add_overflow(t10, t24, &r25);
    if (o26) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 504, 14);
    uint64_t t27 = r25;
    gm_l2 = t27;
    void * t28 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t30 = gm_l2;
    uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
    if (o32) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 505, 14);
    uint64_t t33 = r31;
    uint8_t t34 = (t33 < t29);
    if (t34) {
        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)t33 * 1));
        gm_tqs5p4n2tq19v t36;
        GM_ST(uint8_t, ((uint8_t *)&t36), t35);
        ((uint8_t *)&t36)[1] = 1;
        gm_l10 = t36;
    } else {
        gm_tqs5p4n2tq19v t37;
        memset(&t37, 0, sizeof t37);
        gm_l10 = t37;
    }
    gm_tqs5p4n2tq19v t38 = gm_l10;
    gm_tqs5p4n2tq19v t39;
    GM_ST(uint8_t, ((uint8_t *)&t39), ((uint8_t)40ULL));
    ((uint8_t *)&t39)[1] = 1;
    uint8_t t40 = (!gm_eqb44cb3cf1n(((uint8_t *)&t38), ((uint8_t *)&t39)));
    if (t40) {
        memset(&(*(gm_tbqli5v4up09m *)gm_out), 0, sizeof (*(gm_tbqli5v4up09m *)gm_out));
        goto gm_fdone;
    }
    uint64_t t41 = gm_l2;
    uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)2ULL), &r42);
    if (o43) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 506, 12);
    uint64_t t44 = r42;
    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t47 = gm_l2;
    uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)2ULL), &r48);
    if (o49) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 506, 27);
    uint64_t t50 = r48;
    uint64_t t51 = (uintptr_t)t50;
    uint64_t t52 = (uintptr_t)t46;
    if (t51 > t52 || t52 > (uintptr_t)t46) gm_trap_slice(t51, t52, t46, gm_src8pvk8vd1qnr1, 506, 25);
    uint64_t t53 = ((uintptr_t)t46) - (uintptr_t)t50;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t45 + (uintptr_t)t50 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
    gm_tf5srh4mp4b3i t55 = gm_f_index_of_hdeg351(t54, ((uint8_t)41ULL));
    gm_l12 = t55;
    uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
    if (t56) {
        uint64_t t57 = GM_LD(uint64_t, ((uint8_t *)&gm_l12));
        gm_l11 = t57;
    } else {
        memset(&(*(gm_tbqli5v4up09m *)gm_out), 0, sizeof (*(gm_tbqli5v4up09m *)gm_out));
        goto gm_fdone;
    }
    uint64_t t58 = gm_l11;
    uint64_t r59; bool o60 = __builtin_add_overflow(t44, t58, &r59);
    if (o60) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 506, 12);
    uint64_t t61 = r59;
    gm_l3 = t61;
    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t64 = gm_l2;
    uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)2ULL), &r65);
    if (o66) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 507, 14);
    uint64_t t67 = r65;
    uint64_t t68 = gm_l3;
    uint64_t t69 = (uintptr_t)t67;
    uint64_t t70 = (uintptr_t)t68;
    if (t69 > t70 || t70 > (uintptr_t)t63) gm_trap_slice(t69, t70, t63, gm_src8pvk8vd1qnr1, 507, 12);
    uint64_t t71 = ((uintptr_t)t68) - (uintptr_t)t67;
    gm_b16_8 t72;
    GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t62 + (uintptr_t)t67 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
    gm_l4 = t72;
    gm_l6 = ((uint64_t)0ULL);
    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    gm_l5 = t73;
    {
        for (;;) {
            uint64_t t74 = gm_l6;
            uint64_t t75 = gm_l5;
            uint8_t t76 = (t74 < t75);
            if (!t76) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t77 = gm_l6;
                        gm_l7 = t77;
                        gm_b16_8 t78 = gm_l4;
                        uint64_t t79 = gm_l7;
                        uint64_t t80 = gm_f_ws_at_dchgqis(t78, t79);
                        uint8_t t81 = (t80 > ((uint64_t)0ULL));
                        if (t81) {
                            memset(&(*(gm_tbqli5v4up09m *)gm_out), 0, sizeof (*(gm_tbqli5v4up09m *)gm_out));
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 508, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t82 = gm_l6;
            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t83;
        }
    }
gm_lb1:;
    {
        void * t84 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t86 = gm_l1;
        uint64_t r87; bool o88 = __builtin_add_overflow(t86, ((uint64_t)1ULL), &r87);
        if (o88) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 511, 15);
        uint64_t t89 = r87;
        uint64_t t90 = gm_l2;
        uint64_t t91 = (uintptr_t)t89;
        uint64_t t92 = (uintptr_t)t90;
        if (t91 > t92 || t92 > (uintptr_t)t85) gm_trap_slice(t91, t92, t85, gm_src8pvk8vd1qnr1, 511, 13);
        uint64_t t93 = ((uintptr_t)t90) - (uintptr_t)t89;
        gm_b16_8 t94;
        GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t84 + (uintptr_t)t89 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
        gm_b16_8 t95 = gm_l4;
        uint64_t t96 = gm_l3;
        uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)1ULL), &r97);
        if (o98) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 511, 46);
        uint64_t t99 = r97;
        gm_tftksr4op114e t100;
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t94);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t95);
        GM_ST(uint64_t, ((uint8_t *)&t100 + 32), t99);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tbqli5v4up09m *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tbqli5v4up09m *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tbqli5v4up09m *)gm_out) + 44, 0);
        GM_ST(gm_tftksr4op114e, ((uint8_t *)&(*(gm_tbqli5v4up09m *)gm_out)), t100);
        ((uint8_t *)&(*(gm_tbqli5v4up09m *)gm_out))[40] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tbqli5v4up09m gm_f_link_ihkl4vd_c(gm_b16_8 a0, uint64_t a1) { gm_tbqli5v4up09m gm_r; gm_f_link_ihkl4vd(&gm_r, a0, a1); return gm_r; }
extern __attribute__((aligned(4))) gm_b16_8 gm_f_render_fmcurbp(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_render_fmcurbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_render_into_o6canda(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_render_into_o6canda F;
    gm_b16_8 gm_l0; /* text */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* lines */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l4; /* line */
    gm_b16_8 gm_l5; /* t */
    gm_tf1bjg81u0glv gm_l7; /* h */
    uint64_t gm_l8; /* level */
    GM_STACK_CHECK(&F, 2420u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l12;
    gm_t8sds1gdern44 gm_l13;
    uint8_t gm_l14;
    gm_b16_8 gm_l15;
    gm_b16_8 gm_l16;
    gm_b16_8 gm_l17;
    uint8_t gm_l18;
    gm_th3eueiipivq6 gm_l19;
    {
        gm_b16_8 t27 = gm_l0;
        gm_b16_8 t28 = gm_f_lines_of_t8v251a((void *)NULL, cx, NULL, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t28;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t29 = gm_l3;
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t31 = (t29 < t30);
                    if (!t31) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t34 = gm_l3;
                            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t32) + (uintptr_t)t34 * 16));
                            gm_l4 = t35;
                            gm_b16_8 t36 = gm_l4;
                            gm_b16_8 t37 = gm_f_trim_start_lj2dhj3(t36);
                            gm_l5 = t37;
                            gm_b16_8 t38 = gm_l4;
                            gm_b16_8 t39 = gm_f_trim_ebi5drb(t38);
                            gm_l12 = t39;
                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t41 = ((t40 == ((uint64_t)0ULL)));
                            if (t41) {
                                uint64_t t42 = gm_l3;
                                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                                if (o44) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 184, 13);
                                uint64_t t45 = r43;
                                gm_l3 = t45;
                            } else {
                                {
                                    gm_b16_8 t46 = gm_l5;
                                    gm_b16_8 t47;
                                    GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s7un5bnoqg548));
                                    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(3));
                                    uint8_t t48 = gm_f_starts_with_6vvt01e(t46, t47);
                                    if (t48) {
                                        uint64_t t49 = gm_l3;
                                        uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                                        if (o51) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 186, 13);
                                        uint64_t t52 = r50;
                                        gm_l3 = t52;
                                        gm_trqfvmjtt4sij t53;
                                        gm_f_list_epvducg((void *)&t53, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l6 = t53;
                                        {
                                            for (;;) {
                                                uint64_t t54 = gm_l3;
                                                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint8_t t56 = (t54 < t55);
                                                if (!t56) {
                                                    goto gm_lb4;
                                                }
                                                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t59 = gm_l3;
                                                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t57) + (uintptr_t)t59 * 16));
                                                gm_b16_8 t61 = gm_f_trim_start_lj2dhj3(t60);
                                                gm_b16_8 t62;
                                                GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s7un5bnoqg548));
                                                GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(3));
                                                uint8_t t63 = gm_f_starts_with_6vvt01e(t61, t62);
                                                uint8_t t64 = (uint8_t)!t63;
                                                if (!t64) {
                                                    goto gm_lb4;
                                                }
                                                {
                                                    void * t65 = (void *)((uint8_t *)&F.l6);
                                                    void * t66 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                    uint64_t t68 = gm_l3;
                                                    gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)t66) + (uintptr_t)t68 * 16));
                                                    gm_b0_1 t70 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t65, t69);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint64_t t71 = gm_l3;
                                                    uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                                                    if (o73) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 190, 17);
                                                    uint64_t t74 = r72;
                                                    gm_l3 = t74;
                                                }
gm_lb6:;
                                            }
                                        }
gm_lb4:;
                                        uint64_t t75 = gm_l3;
                                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                                        if (o77) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 192, 13);
                                        uint64_t t78 = r76;
                                        gm_l3 = t78;
                                        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                                        void * t81 = gm_l1;
                                        gm_b0_1 t82 = gm_f_code_block_6uq0k78((void *)NULL, cx, NULL, t80, t81);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        {
                                            {
                                                {
                                                    gm_b16_8 t83 = gm_l5;
                                                    gm_f_heading_rm86g4d((void *)&gm_l13, t83);
                                                }
                                                uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l13))[24] != 0);
                                                if (!t84) {
                                                    goto gm_lb8;
                                                }
                                                {
                                                    memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l13), 24);
                                                }
                                                uint64_t t85 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                                                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)3ULL), &r86);
                                                if (o87) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 195, 23);
                                                uint64_t t88 = r86;
                                                uint64_t t89 = (t88 < ((uint64_t)6ULL) ? t88 : ((uint64_t)6ULL));
                                                gm_l8 = t89;
                                                void * t90 = gm_l1;
                                                uint64_t t91 = gm_l8;
                                                gm_t4ce0jd3tdro4 t92;
                                                GM_ST(uint64_t, ((uint8_t *)&t92 + 0), t91);
                                                gm_b0_1 t93 = gm_f_write_j9u0bpk((void *)NULL, cx, NULL, t90, t92);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                                                void * t95 = gm_l1;
                                                gm_b0_1 t96 = gm_f_inline_into_arphbtu((void *)NULL, cx, NULL, t94, t95);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t97 = gm_l1;
                                                uint64_t t98 = gm_l8;
                                                gm_t4ce0jd3tdro4 t99;
                                                GM_ST(uint64_t, ((uint8_t *)&t99 + 0), t98);
                                                gm_b0_1 t100 = gm_f_write_3bvpoha((void *)NULL, cx, NULL, t97, t99);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t101 = gm_l3;
                                                uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                                                if (o103) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 199, 13);
                                                uint64_t t104 = r102;
                                                gm_l3 = t104;
                                                goto gm_lb7;
                                            }
gm_lb8:;
                                            gm_b16_8 t105 = gm_l4;
                                            uint8_t t106 = gm_f_is_indented_d6n8n8l(t105);
                                            if (t106) {
                                                gm_trqfvmjtt4sij t107;
                                                gm_f_list_epvducg((void *)&t107, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l9 = t107;
                                                {
                                                    for (;;) {
                                                        uint64_t t108 = gm_l3;
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint8_t t110 = (t108 < t109);
                                                        if (!t110) {
                                                            goto gm_lb9;
                                                        }
                                                        void * t111 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t113 = gm_l3;
                                                        gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)t111) + (uintptr_t)t113 * 16));
                                                        uint8_t t115 = gm_f_is_indented_d6n8n8l(t114);
                                                        if (t115) {
                                                            gm_l14 = ((uint8_t)1);
                                                        } else {
                                                            void * t116 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint64_t t118 = gm_l3;
                                                            gm_b16_8 t119 = GM_LD(gm_b16_8, (((uint8_t *)t116) + (uintptr_t)t118 * 16));
                                                            gm_b16_8 t120 = gm_f_trim_ebi5drb(t119);
                                                            gm_l15 = t120;
                                                            uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                            uint8_t t122 = ((t121 == ((uint64_t)0ULL)));
                                                            gm_l14 = t122;
                                                        }
                                                        uint8_t t123 = gm_l14;
                                                        if (!t123) {
                                                            goto gm_lb9;
                                                        }
                                                        {
                                                            void * t124 = (void *)((uint8_t *)&F.l9);
                                                            void * t125 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                            uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint64_t t127 = gm_l3;
                                                            uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)t125) + (uintptr_t)t127 * 16) + 8));
                                                            uint8_t t129 = (t128 >= ((uint64_t)4ULL));
                                                            if (t129) {
                                                                void * t130 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint64_t t132 = gm_l3;
                                                                void * t133 = GM_LD(void *, (((uint8_t *)t130) + (uintptr_t)t132 * 16));
                                                                uint64_t t134 = GM_LD(uint64_t, ((((uint8_t *)t130) + (uintptr_t)t132 * 16) + 8));
                                                                uint64_t t135 = (uintptr_t)((uint64_t)4ULL);
                                                                uint64_t t136 = (uintptr_t)t134;
                                                                if (t135 > t136 || t136 > (uintptr_t)t134) gm_trap_slice(t135, t136, t134, gm_src8pvk8vd1qnr1, 203, 51);
                                                                uint64_t t137 = ((uintptr_t)t134) - (uintptr_t)((uint64_t)4ULL);
                                                                gm_b16_8 t138;
                                                                GM_ST(void *, (uint8_t *)&t138, (void *)(((uint8_t *)t133 + (uintptr_t)((uint64_t)4ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(t137));
                                                                gm_l16 = t138;
                                                            } else {
                                                                gm_b16_8 t139;
                                                                GM_ST(void *, (uint8_t *)&t139, (void *)(gm_sr4qbrk6tlgaa));
                                                                GM_ST(uintptr_t, (uint8_t *)&t139 + 8, (uintptr_t)(0));
                                                                gm_l16 = t139;
                                                            }
                                                            gm_b16_8 t140 = gm_l16;
                                                            gm_b0_1 t141 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t124, t140);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint64_t t142 = gm_l3;
                                                            uint64_t r143; bool o144 = __builtin_add_overflow(t142, ((uint64_t)1ULL), &r143);
                                                            if (o144) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 204, 17);
                                                            uint64_t t145 = r143;
                                                            gm_l3 = t145;
                                                        }
gm_lb11:;
                                                    }
                                                }
gm_lb9:;
                                                {
                                                    for (;;) {
                                                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                        uint8_t t147 = (t146 > ((uint64_t)0ULL));
                                                        if (!t147) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t148 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                        uint64_t x153 = t150;
                                                        uint64_t r151 = (uint64_t)(x153 - ((uint64_t)1ULL)); bool o152 = r151 > x153;
                                                        if (o152) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 206, 41);
                                                        uint64_t t154 = r151;
                                                        if ((uintptr_t)t154 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t154, t149, gm_src8pvk8vd1qnr1, 206, 36);
                                                        uint64_t t155 = GM_LD(uint64_t, ((((uint8_t *)t148) + (uintptr_t)t154 * 16) + 8));
                                                        uint8_t t156 = ((t155 == ((uint64_t)0ULL)));
                                                        if (!t156) {
                                                            goto gm_lb12;
                                                        }
                                                        {
                                                            void * t157 = (void *)((uint8_t *)&F.l9);
                                                            gm_th2lqbo77pvsc t158;
                                                            gm_f_pop_vr08sii((void *)&t158, t157);
                                                        }
gm_lb14:;
                                                    }
                                                }
gm_lb12:;
                                                gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                                                gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                                                void * t161 = gm_l1;
                                                gm_b0_1 t162 = gm_f_code_block_6uq0k78((void *)NULL, cx, NULL, t160, t161);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                gm_b16_8 t163 = gm_l5;
                                                gm_b16_8 t164;
                                                GM_ST(void *, (uint8_t *)&t164, (void *)(gm_sm5be4659ulci));
                                                GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(1));
                                                uint8_t t165 = gm_f_starts_with_6vvt01e(t163, t164);
                                                if (t165) {
                                                    gm_trqfvmjtt4sij t166;
                                                    gm_f_list_epvducg((void *)&t166, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l10 = t166;
                                                    void * t167 = (void *)((uint8_t *)&F.l10);
                                                    void * t168 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                    uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                    uint64_t t170 = (uintptr_t)((uint64_t)1ULL);
                                                    uint64_t t171 = (uintptr_t)t169;
                                                    if (t170 > t171 || t171 > (uintptr_t)t169) gm_trap_slice(t170, t171, t169, gm_src8pvk8vd1qnr1, 210, 40);
                                                    uint64_t t172 = ((uintptr_t)t169) - (uintptr_t)((uint64_t)1ULL);
                                                    gm_b16_8 t173;
                                                    GM_ST(void *, (uint8_t *)&t173, (void *)(((uint8_t *)t168 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(t172));
                                                    gm_b16_8 t174 = gm_f_strip_one_space_smv2rv8(t173);
                                                    gm_b0_1 t175 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t167, t174);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint64_t t176 = gm_l3;
                                                    uint64_t r177; bool o178 = __builtin_add_overflow(t176, ((uint64_t)1ULL), &r177);
                                                    if (o178) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 211, 13);
                                                    uint64_t t179 = r177;
                                                    gm_l3 = t179;
                                                    {
                                                        for (;;) {
                                                            uint64_t t180 = gm_l3;
                                                            uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint8_t t182 = (t180 < t181);
                                                            if (!t182) {
                                                                goto gm_lb15;
                                                            }
                                                            void * t183 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                            uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint64_t t185 = gm_l3;
                                                            gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)t183) + (uintptr_t)t185 * 16));
                                                            gm_b16_8 t187 = gm_f_trim_start_lj2dhj3(t186);
                                                            gm_b16_8 t188;
                                                            GM_ST(void *, (uint8_t *)&t188, (void *)(gm_sm5be4659ulci));
                                                            GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(1));
                                                            uint8_t t189 = gm_f_starts_with_6vvt01e(t187, t188);
                                                            if (!t189) {
                                                                goto gm_lb15;
                                                            }
                                                            {
                                                                void * t190 = (void *)((uint8_t *)&F.l10);
                                                                void * t191 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint64_t t193 = gm_l3;
                                                                gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)t191) + (uintptr_t)t193 * 16));
                                                                gm_b16_8 t195 = gm_f_trim_start_lj2dhj3(t194);
                                                                gm_l17 = t195;
                                                                void * t196 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                                uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                                uint64_t t198 = (uintptr_t)((uint64_t)1ULL);
                                                                uint64_t t199 = (uintptr_t)t197;
                                                                if (t198 > t199 || t199 > (uintptr_t)t197) gm_trap_slice(t198, t199, t197, gm_src8pvk8vd1qnr1, 213, 44);
                                                                uint64_t t200 = ((uintptr_t)t197) - (uintptr_t)((uint64_t)1ULL);
                                                                gm_b16_8 t201;
                                                                GM_ST(void *, (uint8_t *)&t201, (void *)(((uint8_t *)t196 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(t200));
                                                                gm_b16_8 t202 = gm_f_strip_one_space_smv2rv8(t201);
                                                                gm_b0_1 t203 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t190, t202);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint64_t t204 = gm_l3;
                                                                uint64_t r205; bool o206 = __builtin_add_overflow(t204, ((uint64_t)1ULL), &r205);
                                                                if (o206) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 214, 17);
                                                                uint64_t t207 = r205;
                                                                gm_l3 = t207;
                                                            }
gm_lb17:;
                                                        }
                                                    }
gm_lb15:;
                                                    void * t208 = gm_l1;
                                                    gm_b16_8 t209;
                                                    GM_ST(void *, (uint8_t *)&t209, (void *)(gm_sm9cv8e73t8v3));
                                                    GM_ST(uintptr_t, (uint8_t *)&t209 + 8, (uintptr_t)(13));
                                                    gm_b0_1 t210 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t208, t209);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                                    gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
                                                    gm_b16_8 t213;
                                                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_so514oj5nbhcu));
                                                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(1));
                                                    gm_b16_8 t214 = gm_f_join_e7fm1oo((void *)NULL, cx, NULL, t212, t213);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t215 = gm_l1;
                                                    gm_b0_1 t216 = gm_f_render_into_o6canda((void *)NULL, cx, NULL, t214, t215);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t217 = gm_l1;
                                                    gm_b16_8 t218;
                                                    GM_ST(void *, (uint8_t *)&t218, (void *)(gm_stq0db711o573));
                                                    GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(14));
                                                    gm_b0_1 t219 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t217, t218);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                } else {
                                                    gm_b16_8 t220 = gm_l5;
                                                    gm_f_item_marker_kvo4318((void *)&gm_l19, t220);
                                                    {
                                                        {
                                                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                                                            if (t221) {
                                                                goto gm_lb19;
                                                            }
                                                            gm_l18 = ((uint8_t)0);
                                                            goto gm_lb18;
                                                        }
gm_lb19:;
                                                        {
                                                            gm_l18 = ((uint8_t)1);
                                                            goto gm_lb18;
                                                        }
gm_lb20:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 219, 19);
                                                    }
gm_lb18:;
                                                    uint8_t t222 = gm_l18;
                                                    if (t222) {
                                                        gm_b16_8 t223 = gm_l2;
                                                        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&t223));
                                                        uint64_t t225 = gm_l3;
                                                        void * t226 = gm_l1;
                                                        uint64_t t227 = gm_f_render_list_cq70hce((void *)NULL, cx, NULL, t224, t225, t226);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l3 = t227;
                                                    } else {
                                                        {
                                                            {
                                                                gm_b16_8 t228 = gm_l5;
                                                                gm_b16_8 t229;
                                                                GM_ST(void *, (uint8_t *)&t229, (void *)(gm_s2u5posfkbgnq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(1));
                                                                uint8_t t230 = gm_f_starts_with_6vvt01e(t228, t229);
                                                                if (!t230) {
                                                                    goto gm_lb22;
                                                                }
                                                                uint64_t t231 = gm_l3;
                                                                uint64_t r232; bool o233 = __builtin_add_overflow(t231, ((uint64_t)1ULL), &r232);
                                                                if (o233) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 221, 42);
                                                                uint64_t t234 = r232;
                                                                uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint8_t t236 = (t234 < t235);
                                                                if (!t236) {
                                                                    goto gm_lb22;
                                                                }
                                                                void * t237 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint64_t t239 = gm_l3;
                                                                uint64_t r240; bool o241 = __builtin_add_overflow(t239, ((uint64_t)1ULL), &r240);
                                                                if (o241) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 221, 84);
                                                                uint64_t t242 = r240;
                                                                if ((uintptr_t)t242 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t242, t238, gm_src8pvk8vd1qnr1, 221, 78);
                                                                gm_b16_8 t243 = GM_LD(gm_b16_8, (((uint8_t *)t237) + (uintptr_t)t242 * 16));
                                                                uint8_t t244 = gm_f_is_table_rule_9r0ibck(t243);
                                                                if (!t244) {
                                                                    goto gm_lb22;
                                                                }
                                                                gm_b16_8 t245 = gm_l2;
                                                                gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&t245));
                                                                uint64_t t247 = gm_l3;
                                                                void * t248 = gm_l1;
                                                                uint64_t t249 = gm_f_render_table_67oiva0((void *)NULL, cx, NULL, t246, t247, t248);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l3 = t249;
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                            gm_trqfvmjtt4sij t250;
                                                            gm_f_list_epvducg((void *)&t250, (void *)NULL, cx, NULL);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            F.l11 = t250;
                                                            void * t251 = (void *)((uint8_t *)&F.l11);
                                                            gm_b16_8 t252 = gm_l5;
                                                            gm_b0_1 t253 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t251, t252);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint64_t t254 = gm_l3;
                                                            uint64_t r255; bool o256 = __builtin_add_overflow(t254, ((uint64_t)1ULL), &r255);
                                                            if (o256) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 226, 13);
                                                            uint64_t t257 = r255;
                                                            gm_l3 = t257;
                                                            {
                                                                for (;;) {
                                                                    uint64_t t258 = gm_l3;
                                                                    uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                    uint8_t t260 = (t258 < t259);
                                                                    if (!t260) {
                                                                        goto gm_lb23;
                                                                    }
                                                                    void * t261 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                    uint64_t t263 = gm_l3;
                                                                    gm_b16_8 t264 = GM_LD(gm_b16_8, (((uint8_t *)t261) + (uintptr_t)t263 * 16));
                                                                    uint8_t t265 = gm_f_starts_block_1sq7tuj(t264);
                                                                    uint8_t t266 = (uint8_t)!t265;
                                                                    if (!t266) {
                                                                        goto gm_lb23;
                                                                    }
                                                                    {
                                                                        void * t267 = (void *)((uint8_t *)&F.l11);
                                                                        void * t268 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                        uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                        uint64_t t270 = gm_l3;
                                                                        gm_b16_8 t271 = GM_LD(gm_b16_8, (((uint8_t *)t268) + (uintptr_t)t270 * 16));
                                                                        gm_b16_8 t272 = gm_f_trim_ebi5drb(t271);
                                                                        gm_b0_1 t273 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t267, t272);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        uint64_t t274 = gm_l3;
                                                                        uint64_t r275; bool o276 = __builtin_add_overflow(t274, ((uint64_t)1ULL), &r275);
                                                                        if (o276) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 229, 17);
                                                                        uint64_t t277 = r275;
                                                                        gm_l3 = t277;
                                                                    }
gm_lb25:;
                                                                }
                                                            }
gm_lb23:;
                                                            void * t278 = gm_l1;
                                                            gm_b16_8 t279;
                                                            GM_ST(void *, (uint8_t *)&t279, (void *)(gm_sciqh24mne54a));
                                                            GM_ST(uintptr_t, (uint8_t *)&t279 + 8, (uintptr_t)(3));
                                                            gm_b0_1 t280 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t278, t279);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                                            gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                                                            gm_b16_8 t283;
                                                            GM_ST(void *, (uint8_t *)&t283, (void *)(gm_s3p0rbs9hc3lg));
                                                            GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(1));
                                                            gm_b16_8 t284 = gm_f_join_e7fm1oo((void *)NULL, cx, NULL, t282, t283);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            void * t285 = gm_l1;
                                                            gm_b0_1 t286 = gm_f_inline_into_arphbtu((void *)NULL, cx, NULL, t284, t285);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            void * t287 = gm_l1;
                                                            gm_b16_8 t288;
                                                            GM_ST(void *, (uint8_t *)&t288, (void *)(gm_s6pceda0js0g8));
                                                            GM_ST(uintptr_t, (uint8_t *)&t288 + 8, (uintptr_t)(5));
                                                            gm_b0_1 t289 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t287, t288);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
gm_lb21:;
                                                    }
                                                }
                                            }
                                        }
gm_lb7:;
                                    }
                                }
                            }
                        }
                    }
gm_lb3:;
                }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_render_into_o6canda_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_render_into_o6canda F;
    gm_b16_8 gm_l0; /* text */
    void * gm_l1; /* out */
    gm_b16_8 gm_l2; /* lines */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l4; /* line */
    gm_b16_8 gm_l5; /* t */
    gm_tf1bjg81u0glv gm_l7; /* h */
    uint64_t gm_l8; /* level */
    GM_STACK_CHECK(&F, 2420u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l12;
    gm_t8sds1gdern44 gm_l13;
    uint8_t gm_l14;
    gm_b16_8 gm_l15;
    gm_b16_8 gm_l16;
    gm_b16_8 gm_l17;
    uint8_t gm_l18;
    gm_th3eueiipivq6 gm_l19;
    {
        gm_b16_8 t27 = gm_l0;
        gm_b16_8 t28 = gm_f_lines_of_t8v251a_sso7d0d((void *)NULL, cx, NULL, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t28;
        gm_l3 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t29 = gm_l3;
                    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    uint8_t t31 = (t29 < t30);
                    if (!t31) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t32 = GM_LD(void *, ((uint8_t *)&gm_l2));
                            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                            uint64_t t34 = gm_l3;
                            gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)t32) + (uintptr_t)t34 * 16));
                            gm_l4 = t35;
                            gm_b16_8 t36 = gm_l4;
                            gm_b16_8 t37 = gm_f_trim_start_lj2dhj3(t36);
                            gm_l5 = t37;
                            gm_b16_8 t38 = gm_l4;
                            gm_b16_8 t39 = gm_f_trim_ebi5drb(t38);
                            gm_l12 = t39;
                            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint8_t t41 = ((t40 == ((uint64_t)0ULL)));
                            if (t41) {
                                uint64_t t42 = gm_l3;
                                uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                                if (o44) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 184, 13);
                                uint64_t t45 = r43;
                                gm_l3 = t45;
                            } else {
                                {
                                    gm_b16_8 t46 = gm_l5;
                                    gm_b16_8 t47;
                                    GM_ST(void *, (uint8_t *)&t47, (void *)(gm_s7un5bnoqg548));
                                    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(3));
                                    uint8_t t48 = gm_f_starts_with_6vvt01e(t46, t47);
                                    if (t48) {
                                        uint64_t t49 = gm_l3;
                                        uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                                        if (o51) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 186, 13);
                                        uint64_t t52 = r50;
                                        gm_l3 = t52;
                                        gm_trqfvmjtt4sij t53;
                                        gm_f_list_epvducg_sso7d0d((void *)&t53, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l6 = t53;
                                        {
                                            for (;;) {
                                                uint64_t t54 = gm_l3;
                                                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint8_t t56 = (t54 < t55);
                                                if (!t56) {
                                                    goto gm_lb4;
                                                }
                                                void * t57 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t59 = gm_l3;
                                                gm_b16_8 t60 = GM_LD(gm_b16_8, (((uint8_t *)t57) + (uintptr_t)t59 * 16));
                                                gm_b16_8 t61 = gm_f_trim_start_lj2dhj3(t60);
                                                gm_b16_8 t62;
                                                GM_ST(void *, (uint8_t *)&t62, (void *)(gm_s7un5bnoqg548));
                                                GM_ST(uintptr_t, (uint8_t *)&t62 + 8, (uintptr_t)(3));
                                                uint8_t t63 = gm_f_starts_with_6vvt01e(t61, t62);
                                                uint8_t t64 = (uint8_t)!t63;
                                                if (!t64) {
                                                    goto gm_lb4;
                                                }
                                                {
                                                    void * t65 = (void *)((uint8_t *)&F.l6);
                                                    void * t66 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                    uint64_t t67 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                    uint64_t t68 = gm_l3;
                                                    gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)t66) + (uintptr_t)t68 * 16));
                                                    gm_b0_1 t70 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t65, t69);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint64_t t71 = gm_l3;
                                                    uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                                                    if (o73) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 190, 17);
                                                    uint64_t t74 = r72;
                                                    gm_l3 = t74;
                                                }
gm_lb6:;
                                            }
                                        }
gm_lb4:;
                                        uint64_t t75 = gm_l3;
                                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                                        if (o77) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 192, 13);
                                        uint64_t t78 = r76;
                                        gm_l3 = t78;
                                        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                                        void * t81 = gm_l1;
                                        gm_b0_1 t82 = gm_f_code_block_6uq0k78_sso7d0d((void *)NULL, cx, NULL, t80, t81);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    } else {
                                        {
                                            {
                                                {
                                                    gm_b16_8 t83 = gm_l5;
                                                    gm_f_heading_rm86g4d((void *)&gm_l13, t83);
                                                }
                                                uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l13))[24] != 0);
                                                if (!t84) {
                                                    goto gm_lb8;
                                                }
                                                {
                                                    memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l13), 24);
                                                }
                                                uint64_t t85 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                                                uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)3ULL), &r86);
                                                if (o87) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 195, 23);
                                                uint64_t t88 = r86;
                                                uint64_t t89 = (t88 < ((uint64_t)6ULL) ? t88 : ((uint64_t)6ULL));
                                                gm_l8 = t89;
                                                void * t90 = gm_l1;
                                                uint64_t t91 = gm_l8;
                                                gm_t4ce0jd3tdro4 t92;
                                                GM_ST(uint64_t, ((uint8_t *)&t92 + 0), t91);
                                                gm_b0_1 t93 = gm_f_write_j9u0bpk_sso7d0d((void *)NULL, cx, NULL, t90, t92);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l7) + 8));
                                                void * t95 = gm_l1;
                                                gm_b0_1 t96 = gm_f_inline_into_arphbtu_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t97 = gm_l1;
                                                uint64_t t98 = gm_l8;
                                                gm_t4ce0jd3tdro4 t99;
                                                GM_ST(uint64_t, ((uint8_t *)&t99 + 0), t98);
                                                gm_b0_1 t100 = gm_f_write_3bvpoha_sso7d0d((void *)NULL, cx, NULL, t97, t99);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t101 = gm_l3;
                                                uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                                                if (o103) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 199, 13);
                                                uint64_t t104 = r102;
                                                gm_l3 = t104;
                                                goto gm_lb7;
                                            }
gm_lb8:;
                                            gm_b16_8 t105 = gm_l4;
                                            uint8_t t106 = gm_f_is_indented_d6n8n8l(t105);
                                            if (t106) {
                                                gm_trqfvmjtt4sij t107;
                                                gm_f_list_epvducg_sso7d0d((void *)&t107, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l9 = t107;
                                                {
                                                    for (;;) {
                                                        uint64_t t108 = gm_l3;
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint8_t t110 = (t108 < t109);
                                                        if (!t110) {
                                                            goto gm_lb9;
                                                        }
                                                        void * t111 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t113 = gm_l3;
                                                        gm_b16_8 t114 = GM_LD(gm_b16_8, (((uint8_t *)t111) + (uintptr_t)t113 * 16));
                                                        uint8_t t115 = gm_f_is_indented_d6n8n8l(t114);
                                                        if (t115) {
                                                            gm_l14 = ((uint8_t)1);
                                                        } else {
                                                            void * t116 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint64_t t118 = gm_l3;
                                                            gm_b16_8 t119 = GM_LD(gm_b16_8, (((uint8_t *)t116) + (uintptr_t)t118 * 16));
                                                            gm_b16_8 t120 = gm_f_trim_ebi5drb(t119);
                                                            gm_l15 = t120;
                                                            uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                            uint8_t t122 = ((t121 == ((uint64_t)0ULL)));
                                                            gm_l14 = t122;
                                                        }
                                                        uint8_t t123 = gm_l14;
                                                        if (!t123) {
                                                            goto gm_lb9;
                                                        }
                                                        {
                                                            void * t124 = (void *)((uint8_t *)&F.l9);
                                                            void * t125 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                            uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint64_t t127 = gm_l3;
                                                            uint64_t t128 = GM_LD(uint64_t, ((((uint8_t *)t125) + (uintptr_t)t127 * 16) + 8));
                                                            uint8_t t129 = (t128 >= ((uint64_t)4ULL));
                                                            if (t129) {
                                                                void * t130 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint64_t t132 = gm_l3;
                                                                void * t133 = GM_LD(void *, (((uint8_t *)t130) + (uintptr_t)t132 * 16));
                                                                uint64_t t134 = GM_LD(uint64_t, ((((uint8_t *)t130) + (uintptr_t)t132 * 16) + 8));
                                                                uint64_t t135 = (uintptr_t)((uint64_t)4ULL);
                                                                uint64_t t136 = (uintptr_t)t134;
                                                                if (t135 > t136 || t136 > (uintptr_t)t134) gm_trap_slice(t135, t136, t134, gm_src8pvk8vd1qnr1, 203, 51);
                                                                uint64_t t137 = ((uintptr_t)t134) - (uintptr_t)((uint64_t)4ULL);
                                                                gm_b16_8 t138;
                                                                GM_ST(void *, (uint8_t *)&t138, (void *)(((uint8_t *)t133 + (uintptr_t)((uint64_t)4ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(t137));
                                                                gm_l16 = t138;
                                                            } else {
                                                                gm_b16_8 t139;
                                                                GM_ST(void *, (uint8_t *)&t139, (void *)(gm_sr4qbrk6tlgaa));
                                                                GM_ST(uintptr_t, (uint8_t *)&t139 + 8, (uintptr_t)(0));
                                                                gm_l16 = t139;
                                                            }
                                                            gm_b16_8 t140 = gm_l16;
                                                            gm_b0_1 t141 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t124, t140);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint64_t t142 = gm_l3;
                                                            uint64_t r143; bool o144 = __builtin_add_overflow(t142, ((uint64_t)1ULL), &r143);
                                                            if (o144) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 204, 17);
                                                            uint64_t t145 = r143;
                                                            gm_l3 = t145;
                                                        }
gm_lb11:;
                                                    }
                                                }
gm_lb9:;
                                                {
                                                    for (;;) {
                                                        uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                        uint8_t t147 = (t146 > ((uint64_t)0ULL));
                                                        if (!t147) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t148 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                        uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                        uint64_t x153 = t150;
                                                        uint64_t r151 = (uint64_t)(x153 - ((uint64_t)1ULL)); bool o152 = r151 > x153;
                                                        if (o152) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 206, 41);
                                                        uint64_t t154 = r151;
                                                        if ((uintptr_t)t154 >= (uintptr_t)(t149)) gm_trap_index((uintptr_t)t154, t149, gm_src8pvk8vd1qnr1, 206, 36);
                                                        uint64_t t155 = GM_LD(uint64_t, ((((uint8_t *)t148) + (uintptr_t)t154 * 16) + 8));
                                                        uint8_t t156 = ((t155 == ((uint64_t)0ULL)));
                                                        if (!t156) {
                                                            goto gm_lb12;
                                                        }
                                                        {
                                                            void * t157 = (void *)((uint8_t *)&F.l9);
                                                            gm_th2lqbo77pvsc t158;
                                                            gm_f_pop_vr08sii((void *)&t158, t157);
                                                        }
gm_lb14:;
                                                    }
                                                }
gm_lb12:;
                                                gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                                                gm_b16_8 t160 = GM_LD(gm_b16_8, ((uint8_t *)&t159));
                                                void * t161 = gm_l1;
                                                gm_b0_1 t162 = gm_f_code_block_6uq0k78_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            } else {
                                                gm_b16_8 t163 = gm_l5;
                                                gm_b16_8 t164;
                                                GM_ST(void *, (uint8_t *)&t164, (void *)(gm_sm5be4659ulci));
                                                GM_ST(uintptr_t, (uint8_t *)&t164 + 8, (uintptr_t)(1));
                                                uint8_t t165 = gm_f_starts_with_6vvt01e(t163, t164);
                                                if (t165) {
                                                    gm_trqfvmjtt4sij t166;
                                                    gm_f_list_epvducg_sso7d0d((void *)&t166, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l10 = t166;
                                                    void * t167 = (void *)((uint8_t *)&F.l10);
                                                    void * t168 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                    uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                    uint64_t t170 = (uintptr_t)((uint64_t)1ULL);
                                                    uint64_t t171 = (uintptr_t)t169;
                                                    if (t170 > t171 || t171 > (uintptr_t)t169) gm_trap_slice(t170, t171, t169, gm_src8pvk8vd1qnr1, 210, 40);
                                                    uint64_t t172 = ((uintptr_t)t169) - (uintptr_t)((uint64_t)1ULL);
                                                    gm_b16_8 t173;
                                                    GM_ST(void *, (uint8_t *)&t173, (void *)(((uint8_t *)t168 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t173 + 8, (uintptr_t)(t172));
                                                    gm_b16_8 t174 = gm_f_strip_one_space_smv2rv8(t173);
                                                    gm_b0_1 t175 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t167, t174);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    uint64_t t176 = gm_l3;
                                                    uint64_t r177; bool o178 = __builtin_add_overflow(t176, ((uint64_t)1ULL), &r177);
                                                    if (o178) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 211, 13);
                                                    uint64_t t179 = r177;
                                                    gm_l3 = t179;
                                                    {
                                                        for (;;) {
                                                            uint64_t t180 = gm_l3;
                                                            uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint8_t t182 = (t180 < t181);
                                                            if (!t182) {
                                                                goto gm_lb15;
                                                            }
                                                            void * t183 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                            uint64_t t184 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint64_t t185 = gm_l3;
                                                            gm_b16_8 t186 = GM_LD(gm_b16_8, (((uint8_t *)t183) + (uintptr_t)t185 * 16));
                                                            gm_b16_8 t187 = gm_f_trim_start_lj2dhj3(t186);
                                                            gm_b16_8 t188;
                                                            GM_ST(void *, (uint8_t *)&t188, (void *)(gm_sm5be4659ulci));
                                                            GM_ST(uintptr_t, (uint8_t *)&t188 + 8, (uintptr_t)(1));
                                                            uint8_t t189 = gm_f_starts_with_6vvt01e(t187, t188);
                                                            if (!t189) {
                                                                goto gm_lb15;
                                                            }
                                                            {
                                                                void * t190 = (void *)((uint8_t *)&F.l10);
                                                                void * t191 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint64_t t193 = gm_l3;
                                                                gm_b16_8 t194 = GM_LD(gm_b16_8, (((uint8_t *)t191) + (uintptr_t)t193 * 16));
                                                                gm_b16_8 t195 = gm_f_trim_start_lj2dhj3(t194);
                                                                gm_l17 = t195;
                                                                void * t196 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                                uint64_t t197 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                                uint64_t t198 = (uintptr_t)((uint64_t)1ULL);
                                                                uint64_t t199 = (uintptr_t)t197;
                                                                if (t198 > t199 || t199 > (uintptr_t)t197) gm_trap_slice(t198, t199, t197, gm_src8pvk8vd1qnr1, 213, 44);
                                                                uint64_t t200 = ((uintptr_t)t197) - (uintptr_t)((uint64_t)1ULL);
                                                                gm_b16_8 t201;
                                                                GM_ST(void *, (uint8_t *)&t201, (void *)(((uint8_t *)t196 + (uintptr_t)((uint64_t)1ULL) * 1)));
                                                                GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(t200));
                                                                gm_b16_8 t202 = gm_f_strip_one_space_smv2rv8(t201);
                                                                gm_b0_1 t203 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t190, t202);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint64_t t204 = gm_l3;
                                                                uint64_t r205; bool o206 = __builtin_add_overflow(t204, ((uint64_t)1ULL), &r205);
                                                                if (o206) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 214, 17);
                                                                uint64_t t207 = r205;
                                                                gm_l3 = t207;
                                                            }
gm_lb17:;
                                                        }
                                                    }
gm_lb15:;
                                                    void * t208 = gm_l1;
                                                    gm_b16_8 t209;
                                                    GM_ST(void *, (uint8_t *)&t209, (void *)(gm_sm9cv8e73t8v3));
                                                    GM_ST(uintptr_t, (uint8_t *)&t209 + 8, (uintptr_t)(13));
                                                    gm_b0_1 t210 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t208, t209);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                                                    gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
                                                    gm_b16_8 t213;
                                                    GM_ST(void *, (uint8_t *)&t213, (void *)(gm_so514oj5nbhcu));
                                                    GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(1));
                                                    gm_b16_8 t214 = gm_f_join_e7fm1oo_sso7d0d((void *)NULL, cx, NULL, t212, t213);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t215 = gm_l1;
                                                    gm_b0_1 t216 = gm_f_render_into_o6canda_sso7d0d((void *)NULL, cx, NULL, t214, t215);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t217 = gm_l1;
                                                    gm_b16_8 t218;
                                                    GM_ST(void *, (uint8_t *)&t218, (void *)(gm_stq0db711o573));
                                                    GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(14));
                                                    gm_b0_1 t219 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t217, t218);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                } else {
                                                    gm_b16_8 t220 = gm_l5;
                                                    gm_f_item_marker_kvo4318((void *)&gm_l19, t220);
                                                    {
                                                        {
                                                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                                                            if (t221) {
                                                                goto gm_lb19;
                                                            }
                                                            gm_l18 = ((uint8_t)0);
                                                            goto gm_lb18;
                                                        }
gm_lb19:;
                                                        {
                                                            gm_l18 = ((uint8_t)1);
                                                            goto gm_lb18;
                                                        }
gm_lb20:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 219, 19);
                                                    }
gm_lb18:;
                                                    uint8_t t222 = gm_l18;
                                                    if (t222) {
                                                        gm_b16_8 t223 = gm_l2;
                                                        gm_b16_8 t224 = GM_LD(gm_b16_8, ((uint8_t *)&t223));
                                                        uint64_t t225 = gm_l3;
                                                        void * t226 = gm_l1;
                                                        uint64_t t227 = gm_f_render_list_cq70hce_sso7d0d((void *)NULL, cx, NULL, t224, t225, t226);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l3 = t227;
                                                    } else {
                                                        {
                                                            {
                                                                gm_b16_8 t228 = gm_l5;
                                                                gm_b16_8 t229;
                                                                GM_ST(void *, (uint8_t *)&t229, (void *)(gm_s2u5posfkbgnq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t229 + 8, (uintptr_t)(1));
                                                                uint8_t t230 = gm_f_starts_with_6vvt01e(t228, t229);
                                                                if (!t230) {
                                                                    goto gm_lb22;
                                                                }
                                                                uint64_t t231 = gm_l3;
                                                                uint64_t r232; bool o233 = __builtin_add_overflow(t231, ((uint64_t)1ULL), &r232);
                                                                if (o233) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 221, 42);
                                                                uint64_t t234 = r232;
                                                                uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint8_t t236 = (t234 < t235);
                                                                if (!t236) {
                                                                    goto gm_lb22;
                                                                }
                                                                void * t237 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                uint64_t t238 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                uint64_t t239 = gm_l3;
                                                                uint64_t r240; bool o241 = __builtin_add_overflow(t239, ((uint64_t)1ULL), &r240);
                                                                if (o241) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 221, 84);
                                                                uint64_t t242 = r240;
                                                                if ((uintptr_t)t242 >= (uintptr_t)(t238)) gm_trap_index((uintptr_t)t242, t238, gm_src8pvk8vd1qnr1, 221, 78);
                                                                gm_b16_8 t243 = GM_LD(gm_b16_8, (((uint8_t *)t237) + (uintptr_t)t242 * 16));
                                                                uint8_t t244 = gm_f_is_table_rule_9r0ibck(t243);
                                                                if (!t244) {
                                                                    goto gm_lb22;
                                                                }
                                                                gm_b16_8 t245 = gm_l2;
                                                                gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&t245));
                                                                uint64_t t247 = gm_l3;
                                                                void * t248 = gm_l1;
                                                                uint64_t t249 = gm_f_render_table_67oiva0_sso7d0d((void *)NULL, cx, NULL, t246, t247, t248);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_l3 = t249;
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                            gm_trqfvmjtt4sij t250;
                                                            gm_f_list_epvducg_sso7d0d((void *)&t250, (void *)NULL, cx, NULL);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            F.l11 = t250;
                                                            void * t251 = (void *)((uint8_t *)&F.l11);
                                                            gm_b16_8 t252 = gm_l5;
                                                            gm_b0_1 t253 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t251, t252);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            uint64_t t254 = gm_l3;
                                                            uint64_t r255; bool o256 = __builtin_add_overflow(t254, ((uint64_t)1ULL), &r255);
                                                            if (o256) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 226, 13);
                                                            uint64_t t257 = r255;
                                                            gm_l3 = t257;
                                                            {
                                                                for (;;) {
                                                                    uint64_t t258 = gm_l3;
                                                                    uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                    uint8_t t260 = (t258 < t259);
                                                                    if (!t260) {
                                                                        goto gm_lb23;
                                                                    }
                                                                    void * t261 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                    uint64_t t263 = gm_l3;
                                                                    gm_b16_8 t264 = GM_LD(gm_b16_8, (((uint8_t *)t261) + (uintptr_t)t263 * 16));
                                                                    uint8_t t265 = gm_f_starts_block_1sq7tuj(t264);
                                                                    uint8_t t266 = (uint8_t)!t265;
                                                                    if (!t266) {
                                                                        goto gm_lb23;
                                                                    }
                                                                    {
                                                                        void * t267 = (void *)((uint8_t *)&F.l11);
                                                                        void * t268 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                                        uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                                        uint64_t t270 = gm_l3;
                                                                        gm_b16_8 t271 = GM_LD(gm_b16_8, (((uint8_t *)t268) + (uintptr_t)t270 * 16));
                                                                        gm_b16_8 t272 = gm_f_trim_ebi5drb(t271);
                                                                        gm_b0_1 t273 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t267, t272);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        uint64_t t274 = gm_l3;
                                                                        uint64_t r275; bool o276 = __builtin_add_overflow(t274, ((uint64_t)1ULL), &r275);
                                                                        if (o276) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 229, 17);
                                                                        uint64_t t277 = r275;
                                                                        gm_l3 = t277;
                                                                    }
gm_lb25:;
                                                                }
                                                            }
gm_lb23:;
                                                            void * t278 = gm_l1;
                                                            gm_b16_8 t279;
                                                            GM_ST(void *, (uint8_t *)&t279, (void *)(gm_sciqh24mne54a));
                                                            GM_ST(uintptr_t, (uint8_t *)&t279 + 8, (uintptr_t)(3));
                                                            gm_b0_1 t280 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t278, t279);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                                                            gm_b16_8 t282 = GM_LD(gm_b16_8, ((uint8_t *)&t281));
                                                            gm_b16_8 t283;
                                                            GM_ST(void *, (uint8_t *)&t283, (void *)(gm_s3p0rbs9hc3lg));
                                                            GM_ST(uintptr_t, (uint8_t *)&t283 + 8, (uintptr_t)(1));
                                                            gm_b16_8 t284 = gm_f_join_e7fm1oo_sso7d0d((void *)NULL, cx, NULL, t282, t283);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            void * t285 = gm_l1;
                                                            gm_b0_1 t286 = gm_f_inline_into_arphbtu_sso7d0d((void *)NULL, cx, NULL, t284, t285);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            void * t287 = gm_l1;
                                                            gm_b16_8 t288;
                                                            GM_ST(void *, (uint8_t *)&t288, (void *)(gm_s6pceda0js0g8));
                                                            GM_ST(uintptr_t, (uint8_t *)&t288 + 8, (uintptr_t)(5));
                                                            gm_b0_1 t289 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t287, t288);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
gm_lb21:;
                                                    }
                                                }
                                            }
                                        }
gm_lb7:;
                                    }
                                }
                            }
                        }
                    }
gm_lb3:;
                }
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
__attribute__((aligned(4))) uint64_t gm_f_render_list_cq70hce(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2) {
    struct gm_fr_render_list_cq70hce F;
    gm_b16_8 gm_l0; /* lines */
    uint64_t gm_l1; /* start */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* numbered */
    gm_b16_8 gm_l5; /* tag */
    gm_b16_8 gm_l6; /* t */
    gm_tf5srh4mp4b3i gm_l7; /* marker */
    gm_b16_8 gm_l9; /* l */
    gm_b16_8 gm_l10; /* text */
    uint8_t gm_l11; /* nested */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* j */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 1534u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l16;
    gm_th3eueiipivq6 gm_l17;
    gm_tf5srh4mp4b3i gm_l18;
    gm_th3eueiipivq6 gm_l19;
    gm_b16_8 gm_l20;
    uint8_t gm_l21;
    gm_tf1bjg81u0glv gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_th3eueiipivq6 gm_l26;
    uint64_t t18 = gm_l1;
    gm_l3 = t18;
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t21 = gm_l3;
    if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_src8pvk8vd1qnr1, 282, 41);
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
    gm_b16_8 t23 = gm_f_trim_start_lj2dhj3(t22);
    gm_f_item_marker_kvo4318((void *)&gm_l17, t23);
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
    if (t24) {
        gm_tf5srh4mp4b3i t25 = GM_LD(gm_tf5srh4mp4b3i, ((uint8_t *)&gm_l17));
        gm_l16 = t25;
    } else {
        uint64_t t26 = gm_l3;
        F.ret = t26;
        goto gm_fret;
    }
    gm_tf5srh4mp4b3i t27 = gm_l16;
    gm_l18 = t27;
    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 8));
    gm_l4 = t28;
    uint8_t t29 = gm_l4;
    if (t29) {
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s0u0sleiibm5v));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
        gm_l5 = t30;
    } else {
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sdogehgrilpeb));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
        gm_l5 = t31;
    }
    void * t32 = gm_l2;
    gm_b16_8 t33 = gm_l5;
    gm_tnpifv20irnph t34;
    GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
    gm_b0_1 t35 = gm_f_write_fgbjr48((void *)NULL, cx, NULL, t32, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            uint64_t t36 = gm_l3;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t41 = gm_l3;
                gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                gm_b16_8 t43 = gm_f_trim_start_lj2dhj3(t42);
                gm_l6 = t43;
                {
                    gm_b16_8 t44 = gm_l6;
                    gm_f_item_marker_kvo4318((void *)&gm_l19, t44);
                }
                uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (t45) {
                    gm_tf5srh4mp4b3i t46 = GM_LD(gm_tf5srh4mp4b3i, ((uint8_t *)&gm_l19));
                    gm_l7 = t46;
                } else {
                    goto gm_lb1;
                }
                uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t48 = gm_l4;
                uint8_t t49 = (!(t47 == t48));
                if (t49) {
                    goto gm_lb1;
                }
                {
                    gm_trqfvmjtt4sij t50;
                    gm_f_list_epvducg((void *)&t50, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l8 = t50;
                }
                void * t51 = (void *)((uint8_t *)&F.l8);
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                uint64_t t55 = (uintptr_t)t54;
                uint64_t t56 = (uintptr_t)t53;
                if (t55 > t56 || t56 > (uintptr_t)t53) gm_trap_slice(t55, t56, t53, gm_src8pvk8vd1qnr1, 290, 19);
                uint64_t t57 = ((uintptr_t)t53) - (uintptr_t)t54;
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t52 + (uintptr_t)t54 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                gm_b0_1 t59 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t51, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t60 = gm_l3;
                uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                if (o62) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 291, 9);
                uint64_t t63 = r61;
                gm_l3 = t63;
                {
                    for (;;) {
                        uint64_t t64 = gm_l3;
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t66 = (t64 < t65);
                        if (!t66) {
                            goto gm_lb4;
                        }
                        {
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t69 = gm_l3;
                            gm_b16_8 t70 = GM_LD(gm_b16_8, (((uint8_t *)t67) + (uintptr_t)t69 * 16));
                            gm_l9 = t70;
                            gm_b16_8 t71 = gm_l9;
                            gm_b16_8 t72 = gm_f_trim_ebi5drb(t71);
                            gm_l20 = t72;
                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t74 = ((t73 == ((uint64_t)0ULL)));
                            if (t74) {
                                {
                                    {
                                        uint64_t t75 = gm_l3;
                                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                                        if (o77) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 297, 20);
                                        uint64_t t78 = r76;
                                        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint8_t t80 = (t78 < t79);
                                        if (!t80) {
                                            goto gm_lb8;
                                        }
                                        void * t81 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint64_t t83 = gm_l3;
                                        uint64_t r84; bool o85 = __builtin_add_overflow(t83, ((uint64_t)1ULL), &r84);
                                        if (o85) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 297, 48);
                                        uint64_t t86 = r84;
                                        if ((uintptr_t)t86 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t86, t82, gm_src8pvk8vd1qnr1, 297, 42);
                                        gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)t81) + (uintptr_t)t86 * 16));
                                        gm_b16_8 t88;
                                        GM_ST(void *, (uint8_t *)&t88, (void *)(gm_sgankvlme129s));
                                        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(2));
                                        uint8_t t89 = gm_f_starts_with_6vvt01e(t87, t88);
                                        if (!t89) {
                                            goto gm_lb8;
                                        }
                                        void * t90 = (void *)((uint8_t *)&F.l8);
                                        gm_b16_8 t91;
                                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(0));
                                        gm_b0_1 t92 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t90, t91);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t93 = gm_l3;
                                        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                                        if (o95) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 299, 21);
                                        uint64_t t96 = r94;
                                        gm_l3 = t96;
                                        goto gm_lb6;
                                    }
gm_lb8:;
                                }
gm_lb7:;
                                goto gm_lb4;
                            }
                            gm_b16_8 t97 = gm_l9;
                            gm_b16_8 t98;
                            GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sgankvlme129s));
                            GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(2));
                            uint8_t t99 = gm_f_starts_with_6vvt01e(t97, t98);
                            if (t99) {
                                gm_l21 = ((uint8_t)1);
                            } else {
                                gm_b16_8 t100 = gm_l9;
                                uint8_t t101 = gm_f_starts_block_1sq7tuj(t100);
                                uint8_t t102 = (uint8_t)!t101;
                                gm_l21 = t102;
                            }
                            uint8_t t103 = gm_l21;
                            if (t103) {
                                void * t104 = (void *)((uint8_t *)&F.l8);
                                gm_b16_8 t105 = gm_l9;
                                gm_b16_8 t106 = gm_f_trim_start_lj2dhj3(t105);
                                gm_b0_1 t107 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t104, t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t108 = gm_l3;
                                uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)1ULL), &r109);
                                if (o110) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 306, 17);
                                uint64_t t111 = r109;
                                gm_l3 = t111;
                            } else {
                                goto gm_lb4;
                            }
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                gm_b16_8 t114;
                GM_ST(void *, (uint8_t *)&t114, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(1));
                gm_b16_8 t115 = gm_f_join_e7fm1oo((void *)NULL, cx, NULL, t113, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t115;
                gm_l11 = ((uint8_t)0);
                gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&t116));
                gm_l12 = t117;
                gm_l13 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t118 = gm_l13;
                        uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint8_t t120 = (t118 < t119);
                        if (!t120) {
                            goto gm_lb9;
                        }
                        {
                            uint64_t t121 = gm_l13;
                            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l12));
                            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint64_t t124 = gm_l13;
                            gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)t122) + (uintptr_t)t124 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l22 + 0), t121);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l22 + 8), t125);
                            {
                                {
                                    uint64_t t126 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                    gm_l14 = t126;
                                    gm_b16_8 t127 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                                    gm_l15 = t127;
                                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t129 = ((t128 == ((uint64_t)0ULL)));
                                    if (t129) {
                                        gm_l23 = ((uint8_t)1);
                                    } else {
                                        uint64_t t130 = gm_l14;
                                        uint8_t t131 = (t130 > ((uint64_t)0ULL));
                                        if (t131) {
                                            gm_b16_8 t132 = gm_l15;
                                            gm_f_item_marker_kvo4318((void *)&gm_l26, t132);
                                            {
                                                {
                                                    uint8_t t133 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
                                                    if (t133) {
                                                        goto gm_lb15;
                                                    }
                                                    gm_l25 = ((uint8_t)0);
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                {
                                                    gm_l25 = ((uint8_t)1);
                                                    goto gm_lb14;
                                                }
gm_lb16:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 314, 41);
                                            }
gm_lb14:;
                                            uint8_t t134 = gm_l25;
                                            gm_l24 = t134;
                                        } else {
                                            gm_l24 = ((uint8_t)0);
                                        }
                                        uint8_t t135 = gm_l24;
                                        gm_l23 = t135;
                                    }
                                    uint8_t t136 = gm_l23;
                                    if (t136) {
                                        gm_l11 = ((uint8_t)1);
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 313, 9);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t137 = gm_l13;
                        uint64_t t138 = (uint64_t)((uint64_t)t137 + (uint64_t)((uint64_t)1ULL));
                        gm_l13 = t138;
                    }
                }
gm_lb9:;
                uint8_t t139 = gm_l11;
                if (t139) {
                    void * t140 = gm_l2;
                    gm_b16_8 t141;
                    GM_ST(void *, (uint8_t *)&t141, (void *)(gm_siselrhsqskvi));
                    GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(5));
                    gm_b0_1 t142 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t140, t141);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t143 = gm_l10;
                    void * t144 = gm_l2;
                    gm_b0_1 t145 = gm_f_render_into_o6canda((void *)NULL, cx, NULL, t143, t144);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t146 = gm_l2;
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_snmep73bl34j8));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(6));
                    gm_b0_1 t148 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t146, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t149 = gm_l2;
                    gm_b16_8 t150;
                    GM_ST(void *, (uint8_t *)&t150, (void *)(gm_slopv2r8r4od2));
                    GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(4));
                    gm_b0_1 t151 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t149, t150);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t152 = gm_l10;
                    gm_b16_8 t153 = gm_f_unwrap_lines_59i2isg((void *)NULL, cx, NULL, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t154 = gm_l2;
                    gm_b0_1 t155 = gm_f_inline_into_arphbtu((void *)NULL, cx, NULL, t153, t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t156 = gm_l2;
                    gm_b16_8 t157;
                    GM_ST(void *, (uint8_t *)&t157, (void *)(gm_snmep73bl34j8));
                    GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(6));
                    gm_b0_1 t158 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t156, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t159 = gm_l2;
    gm_b16_8 t160 = gm_l5;
    gm_tnpifv20irnph t161;
    GM_ST(gm_b16_8, ((uint8_t *)&t161 + 0), t160);
    gm_b0_1 t162 = gm_f_write_6a3aen6((void *)NULL, cx, NULL, t159, t161);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t163 = gm_l3;
    F.ret = t163;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_render_list_cq70hce_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2) {
    struct gm_fr_render_list_cq70hce F;
    gm_b16_8 gm_l0; /* lines */
    uint64_t gm_l1; /* start */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* numbered */
    gm_b16_8 gm_l5; /* tag */
    gm_b16_8 gm_l6; /* t */
    gm_tf5srh4mp4b3i gm_l7; /* marker */
    gm_b16_8 gm_l9; /* l */
    gm_b16_8 gm_l10; /* text */
    uint8_t gm_l11; /* nested */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* j */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 1534u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tf5srh4mp4b3i gm_l16;
    gm_th3eueiipivq6 gm_l17;
    gm_tf5srh4mp4b3i gm_l18;
    gm_th3eueiipivq6 gm_l19;
    gm_b16_8 gm_l20;
    uint8_t gm_l21;
    gm_tf1bjg81u0glv gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    gm_th3eueiipivq6 gm_l26;
    uint64_t t18 = gm_l1;
    gm_l3 = t18;
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t21 = gm_l3;
    if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_src8pvk8vd1qnr1, 282, 41);
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
    gm_b16_8 t23 = gm_f_trim_start_lj2dhj3(t22);
    gm_f_item_marker_kvo4318((void *)&gm_l17, t23);
    uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
    if (t24) {
        gm_tf5srh4mp4b3i t25 = GM_LD(gm_tf5srh4mp4b3i, ((uint8_t *)&gm_l17));
        gm_l16 = t25;
    } else {
        uint64_t t26 = gm_l3;
        F.ret = t26;
        goto gm_fret;
    }
    gm_tf5srh4mp4b3i t27 = gm_l16;
    gm_l18 = t27;
    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 8));
    gm_l4 = t28;
    uint8_t t29 = gm_l4;
    if (t29) {
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s0u0sleiibm5v));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
        gm_l5 = t30;
    } else {
        gm_b16_8 t31;
        GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sdogehgrilpeb));
        GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(2));
        gm_l5 = t31;
    }
    void * t32 = gm_l2;
    gm_b16_8 t33 = gm_l5;
    gm_tnpifv20irnph t34;
    GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
    gm_b0_1 t35 = gm_f_write_fgbjr48_sso7d0d((void *)NULL, cx, NULL, t32, t34);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            uint64_t t36 = gm_l3;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb1;
            }
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t41 = gm_l3;
                gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                gm_b16_8 t43 = gm_f_trim_start_lj2dhj3(t42);
                gm_l6 = t43;
                {
                    gm_b16_8 t44 = gm_l6;
                    gm_f_item_marker_kvo4318((void *)&gm_l19, t44);
                }
                uint8_t t45 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (t45) {
                    gm_tf5srh4mp4b3i t46 = GM_LD(gm_tf5srh4mp4b3i, ((uint8_t *)&gm_l19));
                    gm_l7 = t46;
                } else {
                    goto gm_lb1;
                }
                uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t48 = gm_l4;
                uint8_t t49 = (!(t47 == t48));
                if (t49) {
                    goto gm_lb1;
                }
                {
                    gm_trqfvmjtt4sij t50;
                    gm_f_list_epvducg_sso7d0d((void *)&t50, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l8 = t50;
                }
                void * t51 = (void *)((uint8_t *)&F.l8);
                void * t52 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
                uint64_t t55 = (uintptr_t)t54;
                uint64_t t56 = (uintptr_t)t53;
                if (t55 > t56 || t56 > (uintptr_t)t53) gm_trap_slice(t55, t56, t53, gm_src8pvk8vd1qnr1, 290, 19);
                uint64_t t57 = ((uintptr_t)t53) - (uintptr_t)t54;
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t52 + (uintptr_t)t54 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                gm_b0_1 t59 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t51, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t60 = gm_l3;
                uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)1ULL), &r61);
                if (o62) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 291, 9);
                uint64_t t63 = r61;
                gm_l3 = t63;
                {
                    for (;;) {
                        uint64_t t64 = gm_l3;
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint8_t t66 = (t64 < t65);
                        if (!t66) {
                            goto gm_lb4;
                        }
                        {
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t69 = gm_l3;
                            gm_b16_8 t70 = GM_LD(gm_b16_8, (((uint8_t *)t67) + (uintptr_t)t69 * 16));
                            gm_l9 = t70;
                            gm_b16_8 t71 = gm_l9;
                            gm_b16_8 t72 = gm_f_trim_ebi5drb(t71);
                            gm_l20 = t72;
                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t74 = ((t73 == ((uint64_t)0ULL)));
                            if (t74) {
                                {
                                    {
                                        uint64_t t75 = gm_l3;
                                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                                        if (o77) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 297, 20);
                                        uint64_t t78 = r76;
                                        uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint8_t t80 = (t78 < t79);
                                        if (!t80) {
                                            goto gm_lb8;
                                        }
                                        void * t81 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                        uint64_t t83 = gm_l3;
                                        uint64_t r84; bool o85 = __builtin_add_overflow(t83, ((uint64_t)1ULL), &r84);
                                        if (o85) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 297, 48);
                                        uint64_t t86 = r84;
                                        if ((uintptr_t)t86 >= (uintptr_t)(t82)) gm_trap_index((uintptr_t)t86, t82, gm_src8pvk8vd1qnr1, 297, 42);
                                        gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)t81) + (uintptr_t)t86 * 16));
                                        gm_b16_8 t88;
                                        GM_ST(void *, (uint8_t *)&t88, (void *)(gm_sgankvlme129s));
                                        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(2));
                                        uint8_t t89 = gm_f_starts_with_6vvt01e(t87, t88);
                                        if (!t89) {
                                            goto gm_lb8;
                                        }
                                        void * t90 = (void *)((uint8_t *)&F.l8);
                                        gm_b16_8 t91;
                                        GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sr4qbrk6tlgaa));
                                        GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(0));
                                        gm_b0_1 t92 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t90, t91);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint64_t t93 = gm_l3;
                                        uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                                        if (o95) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 299, 21);
                                        uint64_t t96 = r94;
                                        gm_l3 = t96;
                                        goto gm_lb6;
                                    }
gm_lb8:;
                                }
gm_lb7:;
                                goto gm_lb4;
                            }
                            gm_b16_8 t97 = gm_l9;
                            gm_b16_8 t98;
                            GM_ST(void *, (uint8_t *)&t98, (void *)(gm_sgankvlme129s));
                            GM_ST(uintptr_t, (uint8_t *)&t98 + 8, (uintptr_t)(2));
                            uint8_t t99 = gm_f_starts_with_6vvt01e(t97, t98);
                            if (t99) {
                                gm_l21 = ((uint8_t)1);
                            } else {
                                gm_b16_8 t100 = gm_l9;
                                uint8_t t101 = gm_f_starts_block_1sq7tuj(t100);
                                uint8_t t102 = (uint8_t)!t101;
                                gm_l21 = t102;
                            }
                            uint8_t t103 = gm_l21;
                            if (t103) {
                                void * t104 = (void *)((uint8_t *)&F.l8);
                                gm_b16_8 t105 = gm_l9;
                                gm_b16_8 t106 = gm_f_trim_start_lj2dhj3(t105);
                                gm_b0_1 t107 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t104, t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t108 = gm_l3;
                                uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)1ULL), &r109);
                                if (o110) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 306, 17);
                                uint64_t t111 = r109;
                                gm_l3 = t111;
                            } else {
                                goto gm_lb4;
                            }
                        }
gm_lb6:;
                    }
                }
gm_lb4:;
                gm_b16_8 t112 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
                gm_b16_8 t114;
                GM_ST(void *, (uint8_t *)&t114, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(1));
                gm_b16_8 t115 = gm_f_join_e7fm1oo_sso7d0d((void *)NULL, cx, NULL, t113, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l10 = t115;
                gm_l11 = ((uint8_t)0);
                gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&t116));
                gm_l12 = t117;
                gm_l13 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t118 = gm_l13;
                        uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint8_t t120 = (t118 < t119);
                        if (!t120) {
                            goto gm_lb9;
                        }
                        {
                            uint64_t t121 = gm_l13;
                            void * t122 = GM_LD(void *, ((uint8_t *)&gm_l12));
                            uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint64_t t124 = gm_l13;
                            gm_b16_8 t125 = GM_LD(gm_b16_8, (((uint8_t *)t122) + (uintptr_t)t124 * 16));
                            GM_ST(uint64_t, ((uint8_t *)&gm_l22 + 0), t121);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l22 + 8), t125);
                            {
                                {
                                    uint64_t t126 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                    gm_l14 = t126;
                                    gm_b16_8 t127 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                                    gm_l15 = t127;
                                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t129 = ((t128 == ((uint64_t)0ULL)));
                                    if (t129) {
                                        gm_l23 = ((uint8_t)1);
                                    } else {
                                        uint64_t t130 = gm_l14;
                                        uint8_t t131 = (t130 > ((uint64_t)0ULL));
                                        if (t131) {
                                            gm_b16_8 t132 = gm_l15;
                                            gm_f_item_marker_kvo4318((void *)&gm_l26, t132);
                                            {
                                                {
                                                    uint8_t t133 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
                                                    if (t133) {
                                                        goto gm_lb15;
                                                    }
                                                    gm_l25 = ((uint8_t)0);
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                {
                                                    gm_l25 = ((uint8_t)1);
                                                    goto gm_lb14;
                                                }
gm_lb16:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 314, 41);
                                            }
gm_lb14:;
                                            uint8_t t134 = gm_l25;
                                            gm_l24 = t134;
                                        } else {
                                            gm_l24 = ((uint8_t)0);
                                        }
                                        uint8_t t135 = gm_l24;
                                        gm_l23 = t135;
                                    }
                                    uint8_t t136 = gm_l23;
                                    if (t136) {
                                        gm_l11 = ((uint8_t)1);
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 313, 9);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t137 = gm_l13;
                        uint64_t t138 = (uint64_t)((uint64_t)t137 + (uint64_t)((uint64_t)1ULL));
                        gm_l13 = t138;
                    }
                }
gm_lb9:;
                uint8_t t139 = gm_l11;
                if (t139) {
                    void * t140 = gm_l2;
                    gm_b16_8 t141;
                    GM_ST(void *, (uint8_t *)&t141, (void *)(gm_siselrhsqskvi));
                    GM_ST(uintptr_t, (uint8_t *)&t141 + 8, (uintptr_t)(5));
                    gm_b0_1 t142 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t140, t141);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t143 = gm_l10;
                    void * t144 = gm_l2;
                    gm_b0_1 t145 = gm_f_render_into_o6canda_sso7d0d((void *)NULL, cx, NULL, t143, t144);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t146 = gm_l2;
                    gm_b16_8 t147;
                    GM_ST(void *, (uint8_t *)&t147, (void *)(gm_snmep73bl34j8));
                    GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(6));
                    gm_b0_1 t148 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t146, t147);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    void * t149 = gm_l2;
                    gm_b16_8 t150;
                    GM_ST(void *, (uint8_t *)&t150, (void *)(gm_slopv2r8r4od2));
                    GM_ST(uintptr_t, (uint8_t *)&t150 + 8, (uintptr_t)(4));
                    gm_b0_1 t151 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t149, t150);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t152 = gm_l10;
                    gm_b16_8 t153 = gm_f_unwrap_lines_59i2isg_sso7d0d((void *)NULL, cx, NULL, t152);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t154 = gm_l2;
                    gm_b0_1 t155 = gm_f_inline_into_arphbtu_sso7d0d((void *)NULL, cx, NULL, t153, t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t156 = gm_l2;
                    gm_b16_8 t157;
                    GM_ST(void *, (uint8_t *)&t157, (void *)(gm_snmep73bl34j8));
                    GM_ST(uintptr_t, (uint8_t *)&t157 + 8, (uintptr_t)(6));
                    gm_b0_1 t158 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t156, t157);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t159 = gm_l2;
    gm_b16_8 t160 = gm_l5;
    gm_tnpifv20irnph t161;
    GM_ST(gm_b16_8, ((uint8_t *)&t161 + 0), t160);
    gm_b0_1 t162 = gm_f_write_6a3aen6_sso7d0d((void *)NULL, cx, NULL, t159, t161);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t163 = gm_l3;
    F.ret = t163;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_render_table_67oiva0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2) {
    struct gm_fr_render_table_67oiva0 F;
    gm_b16_8 gm_l0; /* lines */
    uint64_t gm_l1; /* start */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* c */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* c */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t15 = gm_l1;
    gm_l3 = t15;
    void * t16 = gm_l2;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sblomia8fb3mu));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(19));
    gm_b0_1 t18 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t21 = gm_l3;
    if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_src8pvk8vd1qnr1, 362, 20);
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
    gm_b16_8 t23 = gm_f_cells_ud23es9((void *)NULL, cx, NULL, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t23;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l5;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t29 = gm_l5;
                {
                    {
                        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t27) + (uintptr_t)t29 * 16));
                        gm_l6 = t30;
                        void * t31 = gm_l2;
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_shnk1stovqggp));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(4));
                        gm_b0_1 t33 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t34 = gm_l6;
                        void * t35 = gm_l2;
                        gm_b0_1 t36 = gm_f_inline_into_arphbtu((void *)NULL, cx, NULL, t34, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t37 = gm_l2;
                        gm_b16_8 t38;
                        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_savlppb39i8g6));
                        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(5));
                        gm_b0_1 t39 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 362, 5);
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
    void * t42 = gm_l2;
    gm_b16_8 t43;
    GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s0c4i5le3mc2l));
    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(22));
    gm_b0_1 t44 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t45 = gm_l3;
    uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)2ULL), &r46);
    if (o47) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 368, 5);
    uint64_t t48 = r46;
    gm_l3 = t48;
    {
        for (;;) {
            uint64_t t49 = gm_l3;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb6;
            }
            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t54 = gm_l3;
            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t52) + (uintptr_t)t54 * 16));
            gm_b16_8 t56 = gm_f_trim_start_lj2dhj3(t55);
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s2u5posfkbgnq));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
            uint8_t t58 = gm_f_starts_with_6vvt01e(t56, t57);
            if (!t58) {
                goto gm_lb6;
            }
            {
                void * t59 = gm_l2;
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s2r68j08i2lia));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(4));
                gm_b0_1 t61 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t59, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t64 = gm_l3;
                gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)t62) + (uintptr_t)t64 * 16));
                gm_b16_8 t66 = gm_f_cells_ud23es9((void *)NULL, cx, NULL, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t66;
                gm_l8 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t67 = gm_l8;
                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint8_t t69 = (t67 < t68);
                        if (!t69) {
                            goto gm_lb9;
                        }
                        {
                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t72 = gm_l8;
                            {
                                {
                                    gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t70) + (uintptr_t)t72 * 16));
                                    gm_l9 = t73;
                                    void * t74 = gm_l2;
                                    gm_b16_8 t75;
                                    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_shb921rk4rkpo));
                                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(4));
                                    gm_b0_1 t76 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t74, t75);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t77 = gm_l9;
                                    void * t78 = gm_l2;
                                    gm_b0_1 t79 = gm_f_inline_into_arphbtu((void *)NULL, cx, NULL, t77, t78);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t80 = gm_l2;
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sg344a2p7u6i6));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(5));
                                    gm_b0_1 t82 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t80, t81);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 371, 9);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t83 = gm_l8;
                        uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
                        gm_l8 = t84;
                    }
                }
gm_lb9:;
                void * t85 = gm_l2;
                gm_b16_8 t86;
                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sbdlpmcdardns));
                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(6));
                gm_b0_1 t87 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 377, 9);
                uint64_t t91 = r89;
                gm_l3 = t91;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    void * t92 = gm_l2;
    gm_b16_8 t93;
    GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sel2d9vtaa0ba));
    GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(18));
    gm_b0_1 t94 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t95 = gm_l3;
    F.ret = t95;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_render_table_67oiva0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1, void * a2) {
    struct gm_fr_render_table_67oiva0 F;
    gm_b16_8 gm_l0; /* lines */
    uint64_t gm_l1; /* start */
    void * gm_l2; /* out */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* c */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* c */
    GM_STACK_CHECK(&F, 796u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t15 = gm_l1;
    gm_l3 = t15;
    void * t16 = gm_l2;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sblomia8fb3mu));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(19));
    gm_b0_1 t18 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t21 = gm_l3;
    if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_src8pvk8vd1qnr1, 362, 20);
    gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
    gm_b16_8 t23 = gm_f_cells_ud23es9_sso7d0d((void *)NULL, cx, NULL, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t23;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l5;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t29 = gm_l5;
                {
                    {
                        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t27) + (uintptr_t)t29 * 16));
                        gm_l6 = t30;
                        void * t31 = gm_l2;
                        gm_b16_8 t32;
                        GM_ST(void *, (uint8_t *)&t32, (void *)(gm_shnk1stovqggp));
                        GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(4));
                        gm_b0_1 t33 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t34 = gm_l6;
                        void * t35 = gm_l2;
                        gm_b0_1 t36 = gm_f_inline_into_arphbtu_sso7d0d((void *)NULL, cx, NULL, t34, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t37 = gm_l2;
                        gm_b16_8 t38;
                        GM_ST(void *, (uint8_t *)&t38, (void *)(gm_savlppb39i8g6));
                        GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(5));
                        gm_b0_1 t39 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t37, t38);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 362, 5);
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
    void * t42 = gm_l2;
    gm_b16_8 t43;
    GM_ST(void *, (uint8_t *)&t43, (void *)(gm_s0c4i5le3mc2l));
    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(22));
    gm_b0_1 t44 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t42, t43);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t45 = gm_l3;
    uint64_t r46; bool o47 = __builtin_add_overflow(t45, ((uint64_t)2ULL), &r46);
    if (o47) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 368, 5);
    uint64_t t48 = r46;
    gm_l3 = t48;
    {
        for (;;) {
            uint64_t t49 = gm_l3;
            uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t51 = (t49 < t50);
            if (!t51) {
                goto gm_lb6;
            }
            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t54 = gm_l3;
            gm_b16_8 t55 = GM_LD(gm_b16_8, (((uint8_t *)t52) + (uintptr_t)t54 * 16));
            gm_b16_8 t56 = gm_f_trim_start_lj2dhj3(t55);
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_s2u5posfkbgnq));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
            uint8_t t58 = gm_f_starts_with_6vvt01e(t56, t57);
            if (!t58) {
                goto gm_lb6;
            }
            {
                void * t59 = gm_l2;
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_s2r68j08i2lia));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(4));
                gm_b0_1 t61 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t59, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t64 = gm_l3;
                gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)t62) + (uintptr_t)t64 * 16));
                gm_b16_8 t66 = gm_f_cells_ud23es9_sso7d0d((void *)NULL, cx, NULL, t65);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l7 = t66;
                gm_l8 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t67 = gm_l8;
                        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint8_t t69 = (t67 < t68);
                        if (!t69) {
                            goto gm_lb9;
                        }
                        {
                            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l7));
                            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                            uint64_t t72 = gm_l8;
                            {
                                {
                                    gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)t70) + (uintptr_t)t72 * 16));
                                    gm_l9 = t73;
                                    void * t74 = gm_l2;
                                    gm_b16_8 t75;
                                    GM_ST(void *, (uint8_t *)&t75, (void *)(gm_shb921rk4rkpo));
                                    GM_ST(uintptr_t, (uint8_t *)&t75 + 8, (uintptr_t)(4));
                                    gm_b0_1 t76 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t74, t75);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t77 = gm_l9;
                                    void * t78 = gm_l2;
                                    gm_b0_1 t79 = gm_f_inline_into_arphbtu_sso7d0d((void *)NULL, cx, NULL, t77, t78);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t80 = gm_l2;
                                    gm_b16_8 t81;
                                    GM_ST(void *, (uint8_t *)&t81, (void *)(gm_sg344a2p7u6i6));
                                    GM_ST(uintptr_t, (uint8_t *)&t81 + 8, (uintptr_t)(5));
                                    gm_b0_1 t82 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t80, t81);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 371, 9);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t83 = gm_l8;
                        uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
                        gm_l8 = t84;
                    }
                }
gm_lb9:;
                void * t85 = gm_l2;
                gm_b16_8 t86;
                GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sbdlpmcdardns));
                GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(6));
                gm_b0_1 t87 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t88 = gm_l3;
                uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                if (o90) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 377, 9);
                uint64_t t91 = r89;
                gm_l3 = t91;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    void * t92 = gm_l2;
    gm_b16_8 t93;
    GM_ST(void *, (uint8_t *)&t93, (void *)(gm_sel2d9vtaa0ba));
    GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(18));
    gm_b0_1 t94 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t95 = gm_l3;
    F.ret = t95;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_safe_url_bhj1jha(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_safe_url_bhj1jha F;
    gm_b16_8 gm_l0; /* url */
    uint64_t gm_l1; /* colon */
    gm_b16_8 gm_l2; /* scheme */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 371u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tf5srh4mp4b3i gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_b16_8 t7 = gm_l0;
    gm_tf5srh4mp4b3i t8 = gm_f_index_of_hdeg351(t7, ((uint8_t)58ULL));
    gm_l6 = t8;
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
    if (t9) {
        uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
        gm_l1 = t10;
    } else {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    void * t11 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t13 = gm_l1;
    uint64_t t14 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t15 = (uintptr_t)t13;
    if (t14 > t15 || t15 > (uintptr_t)t12) gm_trap_slice(t14, t15, t12, gm_src8pvk8vd1qnr1, 516, 15);
    uint64_t t16 = ((uintptr_t)t13) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(((uint8_t *)t11 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(t16));
    gm_l2 = t17;
    gm_b16_8 t18 = gm_l2;
    gm_l3 = t18;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l4;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t24 = gm_l4;
                {
                    {
                        uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t22) + (uintptr_t)t24 * 1));
                        gm_l5 = t25;
                        uint8_t t26 = gm_l5;
                        gm_toh0ootodhjue t27;
                        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)47ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t27 + 1), ((uint8_t)35ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t27 + 2), ((uint8_t)63ULL));
                        uint8_t t28 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t27) + 0, ((uint8_t *)&t26))) t28 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t27) + 1, ((uint8_t *)&t26))) t28 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t27) + 2, ((uint8_t *)&t26))) t28 = 1;
                        uint8_t t29 = (uint8_t)(t28);
                        if (t29) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 517, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l4;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t31;
        }
    }
gm_lb1:;
    gm_b16_8 t32 = gm_l2;
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s2t6ld4n1pdgu));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(4));
    uint8_t t34 = gm_f_eq_ignore_case_qqsqlkn(t32, t33);
    if (t34) {
        gm_l8 = ((uint8_t)1);
    } else {
        gm_b16_8 t35 = gm_l2;
        gm_b16_8 t36;
        GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s7i070auf0cel));
        GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(5));
        uint8_t t37 = gm_f_eq_ignore_case_qqsqlkn(t35, t36);
        gm_l8 = t37;
    }
    uint8_t t38 = gm_l8;
    if (t38) {
        gm_l7 = ((uint8_t)1);
    } else {
        gm_b16_8 t39 = gm_l2;
        gm_b16_8 t40;
        GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sm9lq3mvrfi15));
        GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(6));
        uint8_t t41 = gm_f_eq_ignore_case_qqsqlkn(t39, t40);
        gm_l7 = t41;
    }
    uint8_t t42 = gm_l7;
    F.ret = t42;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_squash_2iiihih(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_squash_2iiihih F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* pending */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 286u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t5;
    gm_f_list_uvfu1k1((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t5;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint8_t)0);
    {
        for (;;) {
            uint64_t t6 = gm_l2;
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t8 = (t6 < t7);
            if (!t8) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t9 = gm_l0;
                uint64_t t10 = gm_l2;
                uint64_t t11 = gm_f_ws_at_dchgqis(t9, t10);
                gm_l4 = t11;
                uint64_t t12 = gm_l4;
                uint8_t t13 = (t12 > ((uint64_t)0ULL));
                if (t13) {
                    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                    uint8_t t15 = (t14 > ((uint64_t)0ULL));
                    gm_l3 = t15;
                    uint64_t t16 = gm_l2;
                    uint64_t t17 = gm_l4;
                    uint64_t r18; bool o19 = __builtin_add_overflow(t16, t17, &r18);
                    if (o19) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 102, 13);
                    uint64_t t20 = r18;
                    gm_l2 = t20;
                } else {
                    uint8_t t21 = gm_l3;
                    if (t21) {
                        void * t22 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t23 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t22, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_l3 = ((uint8_t)0);
                    void * t24 = (void *)((uint8_t *)&F.l1);
                    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t27 = gm_l2;
                    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src8pvk8vd1qnr1, 106, 22);
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t27 * 1));
                    gm_b0_1 t29 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t24, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t30 = gm_l2;
                    uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                    if (o32) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 107, 13);
                    uint64_t t33 = r31;
                    gm_l2 = t33;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_squash_2iiihih_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_squash_2iiihih F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* pending */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 286u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t5;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t5;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint8_t)0);
    {
        for (;;) {
            uint64_t t6 = gm_l2;
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t8 = (t6 < t7);
            if (!t8) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t9 = gm_l0;
                uint64_t t10 = gm_l2;
                uint64_t t11 = gm_f_ws_at_dchgqis(t9, t10);
                gm_l4 = t11;
                uint64_t t12 = gm_l4;
                uint8_t t13 = (t12 > ((uint64_t)0ULL));
                if (t13) {
                    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
                    uint8_t t15 = (t14 > ((uint64_t)0ULL));
                    gm_l3 = t15;
                    uint64_t t16 = gm_l2;
                    uint64_t t17 = gm_l4;
                    uint64_t r18; bool o19 = __builtin_add_overflow(t16, t17, &r18);
                    if (o19) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 102, 13);
                    uint64_t t20 = r18;
                    gm_l2 = t20;
                } else {
                    uint8_t t21 = gm_l3;
                    if (t21) {
                        void * t22 = (void *)((uint8_t *)&F.l1);
                        gm_b0_1 t23 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t22, ((uint8_t)32ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_l3 = ((uint8_t)0);
                    void * t24 = (void *)((uint8_t *)&F.l1);
                    void * t25 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t27 = gm_l2;
                    if ((uintptr_t)t27 >= (uintptr_t)(t26)) gm_trap_index((uintptr_t)t27, t26, gm_src8pvk8vd1qnr1, 106, 22);
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t25) + (uintptr_t)t27 * 1));
                    gm_b0_1 t29 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t24, t28);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t30 = gm_l2;
                    uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                    if (o32) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 107, 13);
                    uint64_t t33 = r31;
                    gm_l2 = t33;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&t34));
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_block_1sq7tuj(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_block_1sq7tuj F;
    gm_b16_8 gm_l0; /* line */
    gm_b16_8 gm_l1; /* t */
    GM_STACK_CHECK(&F, 326u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    gm_b16_8 gm_l7;
    uint8_t gm_l8;
    gm_t8sds1gdern44 gm_l9;
    uint8_t gm_l10;
    gm_th3eueiipivq6 gm_l11;
    gm_b16_8 t8 = gm_l0;
    gm_b16_8 t9 = gm_f_trim_start_lj2dhj3(t8);
    gm_l1 = t9;
    gm_b16_8 t10 = gm_l0;
    gm_b16_8 t11 = gm_f_trim_ebi5drb(t10);
    gm_l7 = t11;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
    uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
    if (t13) {
        gm_l6 = ((uint8_t)1);
    } else {
        gm_b16_8 t14 = gm_l1;
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s7un5bnoqg548));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(3));
        uint8_t t16 = gm_f_starts_with_6vvt01e(t14, t15);
        gm_l6 = t16;
    }
    uint8_t t17 = gm_l6;
    if (t17) {
        gm_l5 = ((uint8_t)1);
    } else {
        gm_b16_8 t18 = gm_l1;
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sm5be4659ulci));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(1));
        uint8_t t20 = gm_f_starts_with_6vvt01e(t18, t19);
        gm_l5 = t20;
    }
    uint8_t t21 = gm_l5;
    if (t21) {
        gm_l4 = ((uint8_t)1);
    } else {
        gm_b16_8 t22 = gm_l1;
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s2u5posfkbgnq));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(1));
        uint8_t t24 = gm_f_starts_with_6vvt01e(t22, t23);
        gm_l4 = t24;
    }
    uint8_t t25 = gm_l4;
    if (t25) {
        gm_l3 = ((uint8_t)1);
    } else {
        gm_b16_8 t26 = gm_l1;
        gm_f_heading_rm86g4d((void *)&gm_l9, t26);
        {
            {
                uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l9))[24] != 0);
                if (t27) {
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
            gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 277, 96);
        }
gm_lb1:;
        uint8_t t28 = gm_l8;
        gm_l3 = t28;
    }
    uint8_t t29 = gm_l3;
    if (t29) {
        gm_l2 = ((uint8_t)1);
    } else {
        gm_b16_8 t30 = gm_l1;
        gm_f_item_marker_kvo4318((void *)&gm_l11, t30);
        {
            {
                uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l11))[16] != 0);
                if (t31) {
                    goto gm_lb5;
                }
                gm_l10 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l10 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 277, 122);
        }
gm_lb4:;
        uint8_t t32 = gm_l10;
        gm_l2 = t32;
    }
    uint8_t t33 = gm_l2;
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_strip_one_space_smv2rv8(gm_b16_8 a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_trim_ebi5drb(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_2059dot(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_end_2059dot F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* end */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 210u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l1 = t5;
    {
        for (;;) {
            uint64_t t6 = gm_l1;
            uint8_t t7 = (t6 > ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t8 = gm_l0;
                uint64_t t9 = gm_l1;
                uint64_t t10 = gm_f_ws_before_jst10le(t8, t9);
                gm_l2 = t10;
                uint64_t t11 = gm_l2;
                uint8_t t12 = ((t11 == ((uint64_t)0ULL)));
                if (t12) {
                    goto gm_lb1;
                }
                uint64_t t13 = gm_l1;
                uint64_t t14 = gm_l2;
                uint64_t x17 = t13;
                uint64_t r15 = (uint64_t)(x17 - t14); bool o16 = r15 > x17;
                if (o16) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 84, 9);
                uint64_t t18 = r15;
                gm_l1 = t18;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t21 = gm_l1;
    uint64_t t22 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t20) gm_trap_slice(t22, t23, t20, gm_src8pvk8vd1qnr1, 86, 5);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t19 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_lj2dhj3(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_start_lj2dhj3 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = ((uint64_t)0ULL);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t5 = gm_l0;
                uint64_t t6 = gm_l1;
                uint64_t t7 = gm_f_ws_at_dchgqis(t5, t6);
                gm_l2 = t7;
                uint64_t t8 = gm_l2;
                uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
                if (t9) {
                    goto gm_lb1;
                }
                uint64_t t10 = gm_l1;
                uint64_t t11 = gm_l2;
                uint64_t r12; bool o13 = __builtin_add_overflow(t10, t11, &r12);
                if (o13) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 73, 9);
                uint64_t t14 = r12;
                gm_l1 = t14;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t17 = gm_l1;
    uint64_t t18 = (uintptr_t)t17;
    uint64_t t19 = (uintptr_t)t16;
    if (t18 > t19 || t19 > (uintptr_t)t16) gm_trap_slice(t18, t19, t16, gm_src8pvk8vd1qnr1, 75, 5);
    uint64_t t20 = ((uintptr_t)t16) - (uintptr_t)t17;
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t15 + (uintptr_t)t17 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(t20));
    F.ret = t21;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unwrap_lines_59i2isg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_unwrap_lines_59i2isg F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1((void *)&t7, (void *)NULL, cx, NULL);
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
                        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
                        gm_l4 = t15;
                        void * t16 = (void *)((uint8_t *)&F.l1);
                        uint8_t t17 = gm_l4;
                        uint8_t t18 = ((t17 == ((uint8_t)10ULL)));
                        if (t18) {
                            gm_l5 = ((uint8_t)32ULL);
                        } else {
                            uint8_t t19 = gm_l4;
                            gm_l5 = t19;
                        }
                        uint8_t t20 = gm_l5;
                        gm_b0_1 t21 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t16, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 116, 5);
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
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unwrap_lines_59i2isg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_unwrap_lines_59i2isg F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    gm_trqfvmjtt4sij t7;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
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
                        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t14 * 1));
                        gm_l4 = t15;
                        void * t16 = (void *)((uint8_t *)&F.l1);
                        uint8_t t17 = gm_l4;
                        uint8_t t18 = ((t17 == ((uint8_t)10ULL)));
                        if (t18) {
                            gm_l5 = ((uint8_t)32ULL);
                        } else {
                            uint8_t t19 = gm_l4;
                            gm_l5 = t19;
                        }
                        uint8_t t20 = gm_l5;
                        gm_b0_1 t21 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t16, t20);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 116, 5);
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
    gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_url_path_ul3c89a(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_url_path_ul3c89a F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t19;
    gm_f_list_uvfu1k1((void *)&t19, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t19;
    gm_b16_8 t20 = gm_l0;
    gm_l2 = t20;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l3;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t26 = gm_l3;
                {
                    {
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)t26 * 1));
                        gm_l4 = t27;
                        {
                            {
                                {
                                    {
                                        uint8_t t28 = gm_l4;
                                        uint8_t t29 = (t28 >= ((uint8_t)65ULL));
                                        if (!t29) {
                                            goto gm_lb9;
                                        }
                                        uint8_t t30 = (t28 <= ((uint8_t)90ULL));
                                        if (!t30) {
                                            goto gm_lb9;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t31 = gm_l4;
                                        uint8_t t32 = (t31 >= ((uint8_t)97ULL));
                                        if (!t32) {
                                            goto gm_lb10;
                                        }
                                        uint8_t t33 = (t31 <= ((uint8_t)122ULL));
                                        if (!t33) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t34 = gm_l4;
                                        uint8_t t35 = (t34 >= ((uint8_t)48ULL));
                                        if (!t35) {
                                            goto gm_lb11;
                                        }
                                        uint8_t t36 = (t34 <= ((uint8_t)57ULL));
                                        if (!t36) {
                                            goto gm_lb11;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t37 = gm_l4;
                                        uint8_t t38 = ((t37 == ((uint8_t)45ULL)));
                                        if (!t38) {
                                            goto gm_lb12;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t39 = gm_l4;
                                        uint8_t t40 = ((t39 == ((uint8_t)46ULL)));
                                        if (!t40) {
                                            goto gm_lb13;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t41 = gm_l4;
                                        uint8_t t42 = ((t41 == ((uint8_t)95ULL)));
                                        if (!t42) {
                                            goto gm_lb14;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t43 = gm_l4;
                                        uint8_t t44 = ((t43 == ((uint8_t)126ULL)));
                                        if (!t44) {
                                            goto gm_lb15;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb15:;
                                    {
                                        uint8_t t45 = gm_l4;
                                        uint8_t t46 = ((t45 == ((uint8_t)47ULL)));
                                        if (!t46) {
                                            goto gm_lb16;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb16:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                void * t47 = (void *)((uint8_t *)&F.l1);
                                uint8_t t48 = gm_l4;
                                gm_b0_1 t49 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                void * t50 = (void *)((uint8_t *)&F.l1);
                                uint8_t t51 = gm_l4;
                                gm_t9qkh0rsooc8d t52;
                                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), t51);
                                gm_b0_1 t53 = gm_f_write_h3ti3fb((void *)NULL, cx, NULL, t50, t52);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 141, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 140, 5);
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
    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
    F.ret = t57;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_url_path_ul3c89a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_url_path_ul3c89a F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* b */
    GM_STACK_CHECK(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij t19;
    gm_f_list_uvfu1k1_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t19;
    gm_b16_8 t20 = gm_l0;
    gm_l2 = t20;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l3;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t26 = gm_l3;
                {
                    {
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)t24) + (uintptr_t)t26 * 1));
                        gm_l4 = t27;
                        {
                            {
                                {
                                    {
                                        uint8_t t28 = gm_l4;
                                        uint8_t t29 = (t28 >= ((uint8_t)65ULL));
                                        if (!t29) {
                                            goto gm_lb9;
                                        }
                                        uint8_t t30 = (t28 <= ((uint8_t)90ULL));
                                        if (!t30) {
                                            goto gm_lb9;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t31 = gm_l4;
                                        uint8_t t32 = (t31 >= ((uint8_t)97ULL));
                                        if (!t32) {
                                            goto gm_lb10;
                                        }
                                        uint8_t t33 = (t31 <= ((uint8_t)122ULL));
                                        if (!t33) {
                                            goto gm_lb10;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t34 = gm_l4;
                                        uint8_t t35 = (t34 >= ((uint8_t)48ULL));
                                        if (!t35) {
                                            goto gm_lb11;
                                        }
                                        uint8_t t36 = (t34 <= ((uint8_t)57ULL));
                                        if (!t36) {
                                            goto gm_lb11;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t37 = gm_l4;
                                        uint8_t t38 = ((t37 == ((uint8_t)45ULL)));
                                        if (!t38) {
                                            goto gm_lb12;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t39 = gm_l4;
                                        uint8_t t40 = ((t39 == ((uint8_t)46ULL)));
                                        if (!t40) {
                                            goto gm_lb13;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t41 = gm_l4;
                                        uint8_t t42 = ((t41 == ((uint8_t)95ULL)));
                                        if (!t42) {
                                            goto gm_lb14;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t43 = gm_l4;
                                        uint8_t t44 = ((t43 == ((uint8_t)126ULL)));
                                        if (!t44) {
                                            goto gm_lb15;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb15:;
                                    {
                                        uint8_t t45 = gm_l4;
                                        uint8_t t46 = ((t45 == ((uint8_t)47ULL)));
                                        if (!t46) {
                                            goto gm_lb16;
                                        }
                                        goto gm_lb8;
                                    }
gm_lb16:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                void * t47 = (void *)((uint8_t *)&F.l1);
                                uint8_t t48 = gm_l4;
                                gm_b0_1 t49 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t47, t48);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                void * t50 = (void *)((uint8_t *)&F.l1);
                                uint8_t t51 = gm_l4;
                                gm_t9qkh0rsooc8d t52;
                                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), t51);
                                gm_b0_1 t53 = gm_f_write_h3ti3fb_sso7d0d((void *)NULL, cx, NULL, t50, t52);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 141, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 140, 5);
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
    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&t56));
    F.ret = t57;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_ws_at_dchgqis(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ws_at_dchgqis F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint8_t gm_l2; /* c */
    uint8_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* b1 */
    uint8_t gm_l5; /* b2 */
    uint8_t gm_l6; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 294u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    gm_tqs5p4n2tq19v gm_l12;
    gm_tqs5p4n2tq19v gm_l13;
    gm_tqs5p4n2tq19v gm_l14;
    uint64_t gm_l15;
    uint64_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint64_t gm_l19;
    uint64_t gm_l20;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t12 = gm_l1;
    uint8_t t13 = (t12 < t11);
    if (t13) {
        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1));
        gm_tqs5p4n2tq19v t15;
        GM_ST(uint8_t, ((uint8_t *)&t15), t14);
        ((uint8_t *)&t15)[1] = 1;
        gm_l7 = t15;
    } else {
        gm_tqs5p4n2tq19v t16;
        memset(&t16, 0, sizeof t16);
        gm_l7 = t16;
    }
    gm_tqs5p4n2tq19v t17 = gm_l7;
    gm_l8 = t17;
    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
    if (t18) {
        uint8_t t19 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
        gm_l2 = t19;
    } else {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    uint8_t t20 = gm_l2;
    gm_l3 = t20;
    uint8_t t21 = gm_l3;
    uint8_t t22 = (((uint8_t)9ULL) <= t21);
    if (t22) {
        uint8_t t23 = gm_l3;
        uint8_t t24 = (t23 <= ((uint8_t)13ULL));
        gm_l10 = t24;
    } else {
        gm_l10 = ((uint8_t)0);
    }
    uint8_t t25 = gm_l10;
    if (t25) {
        gm_l9 = ((uint8_t)1);
    } else {
        uint8_t t26 = gm_l2;
        uint8_t t27 = ((t26 == ((uint8_t)32ULL)));
        gm_l9 = t27;
    }
    uint8_t t28 = gm_l9;
    if (t28) {
        F.ret = ((uint64_t)1ULL);
        goto gm_fret;
    }
    uint8_t t29 = gm_l2;
    uint8_t t30 = (t29 < ((uint8_t)194ULL));
    if (t30) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    void * t31 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t33 = gm_l1;
    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
    if (o35) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 47, 17);
    uint64_t t36 = r34;
    uint8_t t37 = (t36 < t32);
    if (t37) {
        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t31) + (uintptr_t)t36 * 1));
        gm_tqs5p4n2tq19v t39;
        GM_ST(uint8_t, ((uint8_t *)&t39), t38);
        ((uint8_t *)&t39)[1] = 1;
        gm_l11 = t39;
    } else {
        gm_tqs5p4n2tq19v t40;
        memset(&t40, 0, sizeof t40);
        gm_l11 = t40;
    }
    gm_tqs5p4n2tq19v t41 = gm_l11;
    gm_l12 = t41;
    uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l12))[1] != 0);
    if (t42) {
        uint8_t t43 = GM_LD(uint8_t, ((uint8_t *)&gm_l12));
        gm_l4 = t43;
    } else {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t46 = gm_l1;
    uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)2ULL), &r47);
    if (o48) gm_trap("integer overflow in `+`", gm_src8pvk8vd1qnr1, 48, 17);
    uint64_t t49 = r47;
    uint8_t t50 = (t49 < t45);
    if (t50) {
        uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t44) + (uintptr_t)t49 * 1));
        gm_tqs5p4n2tq19v t52;
        GM_ST(uint8_t, ((uint8_t *)&t52), t51);
        ((uint8_t *)&t52)[1] = 1;
        gm_l13 = t52;
    } else {
        gm_tqs5p4n2tq19v t53;
        memset(&t53, 0, sizeof t53);
        gm_l13 = t53;
    }
    gm_tqs5p4n2tq19v t54 = gm_l13;
    gm_l14 = t54;
    uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l14))[1] != 0);
    if (t55) {
        uint8_t t56 = GM_LD(uint8_t, ((uint8_t *)&gm_l14));
        gm_l5 = t56;
    } else {
        gm_l5 = ((uint8_t)0ULL);
    }
    uint8_t t57 = gm_l2;
    uint8_t t58 = ((t57 == ((uint8_t)194ULL)));
    if (t58) {
        uint8_t t59 = gm_l4;
        gm_tqs5p4n2tq19v t60;
        GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)133ULL));
        GM_ST(uint8_t, ((uint8_t *)&t60 + 1), ((uint8_t)160ULL));
        uint8_t t61 = 0;
        if (gm_eqjmccqdb90f(((uint8_t *)&t60) + 0, ((uint8_t *)&t59))) t61 = 1;
        if (gm_eqjmccqdb90f(((uint8_t *)&t60) + 1, ((uint8_t *)&t59))) t61 = 1;
        uint8_t t62 = (uint8_t)(t61);
        if (t62) {
            gm_l15 = ((uint64_t)2ULL);
        } else {
            gm_l15 = ((uint64_t)0ULL);
        }
        uint64_t t63 = gm_l15;
        F.ret = t63;
        goto gm_fret;
    }
    uint8_t t64 = gm_l2;
    uint8_t t65 = ((t64 == ((uint8_t)225ULL)));
    if (t65) {
        {
            {
                uint8_t t66 = gm_l4;
                uint8_t t67 = ((t66 == ((uint8_t)154ULL)));
                if (!t67) {
                    goto gm_lb2;
                }
                uint8_t t68 = gm_l5;
                uint8_t t69 = ((t68 == ((uint8_t)128ULL)));
                if (!t69) {
                    goto gm_lb2;
                }
                gm_l16 = ((uint64_t)3ULL);
                goto gm_lb1;
            }
gm_lb2:;
            gm_l16 = ((uint64_t)0ULL);
        }
gm_lb1:;
        uint64_t t70 = gm_l16;
        F.ret = t70;
        goto gm_fret;
    }
    uint8_t t71 = gm_l2;
    uint8_t t72 = ((t71 == ((uint8_t)226ULL)));
    if (t72) {
        {
            {
                uint8_t t73 = gm_l4;
                uint8_t t74 = ((t73 == ((uint8_t)128ULL)));
                if (!t74) {
                    goto gm_lb4;
                }
                uint8_t t75 = gm_l5;
                gm_l6 = t75;
                uint8_t t76 = gm_l6;
                uint8_t t77 = (((uint8_t)128ULL) <= t76);
                if (t77) {
                    uint8_t t78 = gm_l6;
                    uint8_t t79 = (t78 <= ((uint8_t)138ULL));
                    gm_l18 = t79;
                } else {
                    gm_l18 = ((uint8_t)0);
                }
                uint8_t t80 = gm_l18;
                if (t80) {
                    gm_l17 = ((uint8_t)1);
                } else {
                    uint8_t t81 = gm_l5;
                    gm_toh0ootodhjue t82;
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)168ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 1), ((uint8_t)169ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 2), ((uint8_t)175ULL));
                    uint8_t t83 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t82) + 0, ((uint8_t *)&t81))) t83 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t82) + 1, ((uint8_t *)&t81))) t83 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t82) + 2, ((uint8_t *)&t81))) t83 = 1;
                    uint8_t t84 = (uint8_t)(t83);
                    gm_l17 = t84;
                }
                uint8_t t85 = gm_l17;
                if (!t85) {
                    goto gm_lb4;
                }
                F.ret = ((uint64_t)3ULL);
                goto gm_fret;
            }
gm_lb4:;
        }
gm_lb3:;
        {
            {
                uint8_t t86 = gm_l4;
                uint8_t t87 = ((t86 == ((uint8_t)129ULL)));
                if (!t87) {
                    goto gm_lb6;
                }
                uint8_t t88 = gm_l5;
                uint8_t t89 = ((t88 == ((uint8_t)159ULL)));
                if (!t89) {
                    goto gm_lb6;
                }
                gm_l19 = ((uint64_t)3ULL);
                goto gm_lb5;
            }
gm_lb6:;
            gm_l19 = ((uint64_t)0ULL);
        }
gm_lb5:;
        uint64_t t90 = gm_l19;
        F.ret = t90;
        goto gm_fret;
    }
    {
        {
            uint8_t t91 = gm_l2;
            uint8_t t92 = ((t91 == ((uint8_t)227ULL)));
            if (!t92) {
                goto gm_lb8;
            }
            uint8_t t93 = gm_l4;
            uint8_t t94 = ((t93 == ((uint8_t)128ULL)));
            if (!t94) {
                goto gm_lb8;
            }
            uint8_t t95 = gm_l5;
            uint8_t t96 = ((t95 == ((uint8_t)128ULL)));
            if (!t96) {
                goto gm_lb8;
            }
            gm_l20 = ((uint64_t)3ULL);
            goto gm_lb7;
        }
gm_lb8:;
        gm_l20 = ((uint64_t)0ULL);
    }
gm_lb7:;
    uint64_t t97 = gm_l20;
    F.ret = t97;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_ws_before_jst10le(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ws_before_jst10le F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* end */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 206u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = ((uint64_t)1ULL);
    gm_l2 = ((uint64_t)3ULL);
    uint64_t t9 = gm_l3;
    uint64_t t10 = gm_l2;
    uint8_t t11 = (t9 <= t10);
    gm_l4 = t11;
    {
        for (;;) {
            uint8_t t12 = gm_l4;
            if (!t12) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t13 = gm_l3;
                        gm_l5 = t13;
                        {
                            {
                                uint64_t t14 = gm_l1;
                                uint64_t t15 = gm_l5;
                                uint8_t t16 = (t14 >= t15);
                                if (!t16) {
                                    goto gm_lb7;
                                }
                                gm_b16_8 t17 = gm_l0;
                                uint64_t t18 = gm_l1;
                                uint64_t t19 = gm_l5;
                                uint64_t x22 = t18;
                                uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
                                if (o21) gm_trap("integer overflow in `-`", gm_src8pvk8vd1qnr1, 62, 34);
                                uint64_t t23 = r20;
                                uint64_t t24 = gm_f_ws_at_dchgqis(t17, t23);
                                uint64_t t25 = gm_l5;
                                uint8_t t26 = ((t24 == t25));
                                if (!t26) {
                                    goto gm_lb7;
                                }
                                uint64_t t27 = gm_l5;
                                F.ret = t27;
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8pvk8vd1qnr1, 61, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l3;
            uint64_t t29 = gm_l2;
            uint8_t t30 = ((t28 == t29));
            if (t30) {
                gm_l4 = ((uint8_t)0);
            } else {
                uint64_t t31 = gm_l3;
                uint64_t t32 = (uint64_t)((uint64_t)t31 + (uint64_t)((uint64_t)1ULL));
                gm_l3 = t32;
            }
        }
    }
gm_lb1:;
    F.ret = ((uint64_t)0ULL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
