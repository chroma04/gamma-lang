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
typedef struct gm_csc7lc6jlkqkuq { uint64_t f0; uint64_t f1; } gm_csc7lc6jlkqkuq;
typedef struct gm_csfd6et11lk21p { _Bool f0; uint32_t f1; } gm_csfd6et11lk21p;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5rtoqc4emp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_khll001s0sb_t;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_t04llc5uen0qo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; void * f4; } gm_t0m68qtp7uj1u;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint64_t f4; uint32_t f5; uint32_t f6; void * f7; } gm_t1lvkimu9u0hv;
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; } gm_t4h1llua034m2;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t f3; uint8_t p4[3]; void * f4; } gm_t6cngq8lhim84;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t f7; uint8_t p8[3]; uint32_t f8; uint32_t f9; } gm_t98k64j4g45rk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t f5; uint8_t f6; uint8_t p7[2]; uint64_t f7; void * f8; } gm_td7fbab3thbb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tdi0t3ilv4peg;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint8_t p6[4]; void * f6; } gm_tdqpbd1b4j0lu;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_thbsr19fadfjo;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; uint32_t f2; uint8_t pe[4]; } gm_tk20dunvmmkbp;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tn3qmqcq7vsk9;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csc7lc6jlkqkuq) == 16 && _Alignof(gm_csc7lc6jlkqkuq) == 8 && offsetof(gm_csc7lc6jlkqkuq, f0) == 0 && offsetof(gm_csc7lc6jlkqkuq, f1) == 8, "layout of `Mark`");
_Static_assert(sizeof(gm_csfd6et11lk21p) == 8 && _Alignof(gm_csfd6et11lk21p) == 4 && offsetof(gm_csfd6et11lk21p, f0) == 0 && offsetof(gm_csfd6et11lk21p, f1) == 4, "layout of `IntW`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t04llc5uen0qo) == 32 && _Alignof(gm_t04llc5uen0qo) == 8 && offsetof(gm_t04llc5uen0qo, f0) == 0 && offsetof(gm_t04llc5uen0qo, f1) == 4 && offsetof(gm_t04llc5uen0qo, f2) == 8 && offsetof(gm_t04llc5uen0qo, f3) == 12 && offsetof(gm_t04llc5uen0qo, f4) == 16 && offsetof(gm_t04llc5uen0qo, f5) == 24, "layout of `(base: u32, off: u32, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t0m68qtp7uj1u) == 24 && _Alignof(gm_t0m68qtp7uj1u) == 8 && offsetof(gm_t0m68qtp7uj1u, f0) == 0 && offsetof(gm_t0m68qtp7uj1u, f1) == 4 && offsetof(gm_t0m68qtp7uj1u, f2) == 8 && offsetof(gm_t0m68qtp7uj1u, f3) == 12 && offsetof(gm_t0m68qtp7uj1u, f4) == 16, "layout of `(local: u32, off: u32, size: u32, r: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t1lvkimu9u0hv) == 40 && _Alignof(gm_t1lvkimu9u0hv) == 8 && offsetof(gm_t1lvkimu9u0hv, f0) == 0 && offsetof(gm_t1lvkimu9u0hv, f1) == 4 && offsetof(gm_t1lvkimu9u0hv, f2) == 8 && offsetof(gm_t1lvkimu9u0hv, f3) == 12 && offsetof(gm_t1lvkimu9u0hv, f4) == 16 && offsetof(gm_t1lvkimu9u0hv, f5) == 24 && offsetof(gm_t1lvkimu9u0hv, f6) == 28 && offsetof(gm_t1lvkimu9u0hv, f7) == 32, "layout of `(r: u32, p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 a[6]; } gm_t4d1ka1c3gdt5;
_Static_assert(sizeof(gm_t4h1llua034m2) == 16 && _Alignof(gm_t4h1llua034m2) == 8 && offsetof(gm_t4h1llua034m2, f0) == 0 && offsetof(gm_t4h1llua034m2, f1) == 4 && offsetof(gm_t4h1llua034m2, f2) == 8, "layout of `(p: u32, i: u32, esz: u64)`");
typedef struct { gm_ttovhfee8mf28 f0; uint32_t f1; uint32_t f2; } gm_t4t5k7ie8q2ib;
typedef struct { gm_tbl8il92l97ut f0; uint8_t f1; uint8_t pe[7]; } gm_t5lf9i3n1r3co;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
_Static_assert(sizeof(gm_t6cngq8lhim84) == 24 && _Alignof(gm_t6cngq8lhim84) == 8 && offsetof(gm_t6cngq8lhim84, f0) == 0 && offsetof(gm_t6cngq8lhim84, f1) == 4 && offsetof(gm_t6cngq8lhim84, f2) == 8 && offsetof(gm_t6cngq8lhim84, f3) == 12 && offsetof(gm_t6cngq8lhim84, f4) == 16, "layout of `(lo: u32, hi: u32, len: u32, inclusive: bool, n: ^Node)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t98k64j4g45rk) == 40 && _Alignof(gm_t98k64j4g45rk) == 4 && offsetof(gm_t98k64j4g45rk, f0) == 0 && offsetof(gm_t98k64j4g45rk, f1) == 4 && offsetof(gm_t98k64j4g45rk, f2) == 8 && offsetof(gm_t98k64j4g45rk, f3) == 12 && offsetof(gm_t98k64j4g45rk, f4) == 16 && offsetof(gm_t98k64j4g45rk, f5) == 20 && offsetof(gm_t98k64j4g45rk, f6) == 24 && offsetof(gm_t98k64j4g45rk, f7) == 28 && offsetof(gm_t98k64j4g45rk, f8) == 32 && offsetof(gm_t98k64j4g45rk, f9) == 36, "layout of `VmLoop`");
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; } gm_t9d4sf0vqn7dt;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; gm_b16_8 f2; gm_tj2m9dbh1ekv6 f3; void * f4; } gm_t9ka92sj5labh;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; } gm_t9rbkbpjtolar;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; uint32_t f3; uint8_t pe[4]; } gm_taohonfcrgrgb;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_b16_8 f0; gm_tj2m9dbh1ekv6 f1; void * f2; } gm_tbeu0qv6bbs2s;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_td7fbab3thbb2) == 40 && _Alignof(gm_td7fbab3thbb2) == 8 && offsetof(gm_td7fbab3thbb2, f0) == 0 && offsetof(gm_td7fbab3thbb2, f1) == 4 && offsetof(gm_td7fbab3thbb2, f2) == 8 && offsetof(gm_td7fbab3thbb2, f3) == 12 && offsetof(gm_td7fbab3thbb2, f4) == 16 && offsetof(gm_td7fbab3thbb2, f5) == 20 && offsetof(gm_td7fbab3thbb2, f6) == 21 && offsetof(gm_td7fbab3thbb2, f7) == 24 && offsetof(gm_td7fbab3thbb2, f8) == 32, "layout of `(at: u32, p: u32, len: u32, lo: u32, hi: u32, has_len: bool, inclusive: bool, esz: u64, n: ^Node)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_td7tfovebirdn;
_Static_assert(sizeof(gm_tdi0t3ilv4peg) == 40 && _Alignof(gm_tdi0t3ilv4peg) == 8 && offsetof(gm_tdi0t3ilv4peg, f0) == 0 && offsetof(gm_tdi0t3ilv4peg, f1) == 4 && offsetof(gm_tdi0t3ilv4peg, f2) == 8 && offsetof(gm_tdi0t3ilv4peg, f3) == 16 && offsetof(gm_tdi0t3ilv4peg, f4) == 24 && offsetof(gm_tdi0t3ilv4peg, f5) == 28 && offsetof(gm_tdi0t3ilv4peg, f6) == 32, "layout of `(r: u32, p: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tdqpbd1b4j0lu) == 40 && _Alignof(gm_tdqpbd1b4j0lu) == 8 && offsetof(gm_tdqpbd1b4j0lu, f0) == 0 && offsetof(gm_tdqpbd1b4j0lu, f1) == 4 && offsetof(gm_tdqpbd1b4j0lu, f2) == 8 && offsetof(gm_tdqpbd1b4j0lu, f3) == 16 && offsetof(gm_tdqpbd1b4j0lu, f4) == 20 && offsetof(gm_tdqpbd1b4j0lu, f5) == 24 && offsetof(gm_tdqpbd1b4j0lu, f6) == 32, "layout of `(p: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; } gm_tgbgti82mf879;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tj2m9dbh1ekv6 f2; void * f3; } gm_thaddei6om6bp;
_Static_assert(sizeof(gm_thbsr19fadfjo) == 48 && _Alignof(gm_thbsr19fadfjo) == 8 && offsetof(gm_thbsr19fadfjo, f0) == 0 && offsetof(gm_thbsr19fadfjo, f1) == 4 && offsetof(gm_thbsr19fadfjo, f2) == 8 && offsetof(gm_thbsr19fadfjo, f3) == 16 && offsetof(gm_thbsr19fadfjo, f4) == 24 && offsetof(gm_thbsr19fadfjo, f5) == 28 && offsetof(gm_thbsr19fadfjo, f6) == 32 && offsetof(gm_thbsr19fadfjo, f7) == 40, "layout of `(p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tk20dunvmmkbp) == 24 && _Alignof(gm_tk20dunvmmkbp) == 8 && offsetof(gm_tk20dunvmmkbp, f0) == 0 && offsetof(gm_tk20dunvmmkbp, f1) == 8 && offsetof(gm_tk20dunvmmkbp, f2) == 16, "layout of `(id: u32, env: ?^Frame, cx: u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; uint32_t f2; gm_tl874t2atnlh3 f3; } gm_tlhuadprutvd6;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3qmqcq7vsk9) == 32 && _Alignof(gm_tn3qmqcq7vsk9) == 8 && offsetof(gm_tn3qmqcq7vsk9, f0) == 0 && offsetof(gm_tn3qmqcq7vsk9, f1) == 4 && offsetof(gm_tn3qmqcq7vsk9, f2) == 8 && offsetof(gm_tn3qmqcq7vsk9, f3) == 12 && offsetof(gm_tn3qmqcq7vsk9, f4) == 16 && offsetof(gm_tn3qmqcq7vsk9, f5) == 20 && offsetof(gm_tn3qmqcq7vsk9, f6) == 24, "layout of `(r: u32, levels: u32, local: u32, rel: u32, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint8_t p4[4]; void * f4; } gm_to7n9gnqtgp47;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(signed: bool, bits: u32)`");
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tufm7evi61pnh;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_t06kd2nmcgb3u;
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4d1ka1c3gdt5) == 96 && _Alignof(gm_t4d1ka1c3gdt5) == 8 && offsetof(gm_t4d1ka1c3gdt5, a) == 0, "layout of `[6]string`");
_Static_assert(sizeof(gm_t4t5k7ie8q2ib) == 16 && _Alignof(gm_t4t5k7ie8q2ib) == 4 && offsetof(gm_t4t5k7ie8q2ib, f0) == 0 && offsetof(gm_t4t5k7ie8q2ib, f1) == 8 && offsetof(gm_t4t5k7ie8q2ib, f2) == 12, "layout of `(from: IntW, r: u32, a: u32)`");
_Static_assert(sizeof(gm_t5lf9i3n1r3co) == 24 && _Alignof(gm_t5lf9i3n1r3co) == 8 && offsetof(gm_t5lf9i3n1r3co, f0) == 0 && offsetof(gm_t5lf9i3n1r3co, f1) == 16, "layout of `?(e: ^const Expr, l: u32)`");
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint64_t v1; } f1; } gm_t833u93mr4iob;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t9d4sf0vqn7dt) == 16 && _Alignof(gm_t9d4sf0vqn7dt) == 4 && offsetof(gm_t9d4sf0vqn7dt, f0) == 0 && offsetof(gm_t9d4sf0vqn7dt, f1) == 4, "layout of `TraceCall`");
_Static_assert(sizeof(gm_t9ka92sj5labh) == 48 && _Alignof(gm_t9ka92sj5labh) == 8 && offsetof(gm_t9ka92sj5labh, f0) == 0 && offsetof(gm_t9ka92sj5labh, f1) == 8 && offsetof(gm_t9ka92sj5labh, f2) == 16 && offsetof(gm_t9ka92sj5labh, f3) == 32 && offsetof(gm_t9ka92sj5labh, f4) == 40, "layout of `(at: u32, callee: ^Node, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_t9rbkbpjtolar) == 6 && _Alignof(gm_t9rbkbpjtolar) == 1 && offsetof(gm_t9rbkbpjtolar, f0) == 0 && offsetof(gm_t9rbkbpjtolar, f1) == 1 && offsetof(gm_t9rbkbpjtolar, f2) == 2 && offsetof(gm_t9rbkbpjtolar, f3) == 3 && offsetof(gm_t9rbkbpjtolar, f4) == 4 && offsetof(gm_t9rbkbpjtolar, f5) == 5, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword, Keyword)`");
_Static_assert(sizeof(gm_taohonfcrgrgb) == 32 && _Alignof(gm_taohonfcrgrgb) == 8 && offsetof(gm_taohonfcrgrgb, f0) == 0 && offsetof(gm_taohonfcrgrgb, f1) == 16 && offsetof(gm_taohonfcrgrgb, f2) == 20 && offsetof(gm_taohonfcrgrgb, f3) == 24, "layout of `(decls: []const u32, at: u32, size: u32, label: u32)`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbeu0qv6bbs2s) == 32 && _Alignof(gm_tbeu0qv6bbs2s) == 8 && offsetof(gm_tbeu0qv6bbs2s, f0) == 0 && offsetof(gm_tbeu0qv6bbs2s, f1) == 16 && offsetof(gm_tbeu0qv6bbs2s, f2) == 24, "layout of `(args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_b16_8 v1; } f1; } gm_td0ept12e7q8b;
_Static_assert(sizeof(gm_td7tfovebirdn) == 40 && _Alignof(gm_td7tfovebirdn) == 8 && offsetof(gm_td7tfovebirdn, f0) == 0 && offsetof(gm_td7tfovebirdn, f1) == 16 && offsetof(gm_td7tfovebirdn, f2) == 32, "layout of `([]u8, string, u32)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t p2[4]; gm_b16_8 f2; } gm_tf4r0415i49d1;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t f1; uint8_t p2[1]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tfd1kqjeh4les;
_Static_assert(sizeof(gm_tgbgti82mf879) == 32 && _Alignof(gm_tgbgti82mf879) == 8 && offsetof(gm_tgbgti82mf879, f0) == 0 && offsetof(gm_tgbgti82mf879, f1) == 16 && offsetof(gm_tgbgti82mf879, f2) == 24, "layout of `PayloadUnion`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thaddei6om6bp) == 40 && _Alignof(gm_thaddei6om6bp) == 8 && offsetof(gm_thaddei6om6bp, f0) == 0 && offsetof(gm_thaddei6om6bp, f1) == 8 && offsetof(gm_thaddei6om6bp, f2) == 24 && offsetof(gm_thaddei6om6bp, f3) == 32, "layout of `(f: u32, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { gm_tlhuadprutvd6 f0; uint8_t f1; uint8_t pe[7]; } gm_tjq95nkjmop62;
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; } gm_tknqtkodnrrqf;
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
_Static_assert(sizeof(gm_tlhuadprutvd6) == 32 && _Alignof(gm_tlhuadprutvd6) == 8 && offsetof(gm_tlhuadprutvd6, f0) == 0 && offsetof(gm_tlhuadprutvd6, f1) == 8 && offsetof(gm_tlhuadprutvd6, f2) == 16 && offsetof(gm_tlhuadprutvd6, f3) == 20, "layout of `Deferred`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_to7n9gnqtgp47) == 32 && _Alignof(gm_to7n9gnqtgp47) == 8 && offsetof(gm_to7n9gnqtgp47, f0) == 0 && offsetof(gm_to7n9gnqtgp47, f1) == 4 && offsetof(gm_to7n9gnqtgp47, f2) == 12 && offsetof(gm_to7n9gnqtgp47, f3) == 16 && offsetof(gm_to7n9gnqtgp47, f4) == 24, "layout of `(op: UnOp, t: IntW, r: u32, a: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; void * v1; } f1; } gm_tqheog0s00pcc;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tsgq22mtkrem9;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tk20dunvmmkbp v0; gm_td7tfovebirdn v1; gm_t9qkh0rsooc8d v2; } f1; } gm_tte9vgf6noic9;
_Static_assert(sizeof(gm_tufm7evi61pnh) == 24 && _Alignof(gm_tufm7evi61pnh) == 4 && offsetof(gm_tufm7evi61pnh, f0) == 0 && offsetof(gm_tufm7evi61pnh, f1) == 8 && offsetof(gm_tufm7evi61pnh, f2) == 12 && offsetof(gm_tufm7evi61pnh, f3) == 16 && offsetof(gm_tufm7evi61pnh, f4) == 20, "layout of `(how: WordCmp, negated: bool, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_t06kd2nmcgb3u) == 40 && _Alignof(gm_t06kd2nmcgb3u) == 8 && offsetof(gm_t06kd2nmcgb3u, f0) == 0 && offsetof(gm_t06kd2nmcgb3u, f1) == 4 && offsetof(gm_t06kd2nmcgb3u, f2) == 12 && offsetof(gm_t06kd2nmcgb3u, f3) == 20 && offsetof(gm_t06kd2nmcgb3u, f4) == 24 && offsetof(gm_t06kd2nmcgb3u, f5) == 28 && offsetof(gm_t06kd2nmcgb3u, f6) == 32, "layout of `(op: BinOp, t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t833u93mr4iob) == 32 && _Alignof(gm_t833u93mr4iob) == 8 && offsetof(gm_t833u93mr4iob, f0) == 0 && offsetof(gm_t833u93mr4iob, f1) == 8, "layout of `Flow!u64`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; gm_b16_8 v1; } f1; } gm_t934k1j7u70ct;
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_td0ept12e7q8b) == 32 && _Alignof(gm_td0ept12e7q8b) == 8 && offsetof(gm_td0ept12e7q8b, f0) == 0 && offsetof(gm_td0ept12e7q8b, f1) == 8, "layout of `Flow!string`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tf4r0415i49d1) == 48 && _Alignof(gm_tf4r0415i49d1) == 8 && offsetof(gm_tf4r0415i49d1, f0) == 0 && offsetof(gm_tf4r0415i49d1, f1) == 24 && offsetof(gm_tf4r0415i49d1, f2) == 32, "layout of `(effect_: EffectRef, op: u32, args: []^Node)`");
_Static_assert(sizeof(gm_tfd1kqjeh4les) == 16 && _Alignof(gm_tfd1kqjeh4les) == 4 && offsetof(gm_tfd1kqjeh4les, f0) == 0 && offsetof(gm_tfd1kqjeh4les, f1) == 2 && offsetof(gm_tfd1kqjeh4les, f2) == 4 && offsetof(gm_tfd1kqjeh4les, f3) == 8 && offsetof(gm_tfd1kqjeh4les, f4) == 12, "layout of `(op: BinOp, wide: bool, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tjq95nkjmop62) == 40 && _Alignof(gm_tjq95nkjmop62) == 8 && offsetof(gm_tjq95nkjmop62, f0) == 0 && offsetof(gm_tjq95nkjmop62, f1) == 32, "layout of `?Deferred`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tiilmfd16v3fc f1; gm_tte9vgf6noic9 f2; uint64_t f3; uint32_t f4; uint8_t p5[4]; void * f5; uint64_t f6; } gm_tjsm4kosd5pev;
_Static_assert(sizeof(gm_tknqtkodnrrqf) == 36 && _Alignof(gm_tknqtkodnrrqf) == 4 && offsetof(gm_tknqtkodnrrqf, f0) == 0 && offsetof(gm_tknqtkodnrrqf, f1) == 12 && offsetof(gm_tknqtkodnrrqf, f2) == 20 && offsetof(gm_tknqtkodnrrqf, f3) == 28 && offsetof(gm_tknqtkodnrrqf, f4) == 32, "layout of `(op: Builtin, from: IntW, to: IntW, r: u32, a: u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tqheog0s00pcc) == 32 && _Alignof(gm_tqheog0s00pcc) == 8 && offsetof(gm_tqheog0s00pcc, f0) == 0 && offsetof(gm_tqheog0s00pcc, f1) == 8, "layout of `Flow!^CallRec`");
_Static_assert(sizeof(gm_tsgq22mtkrem9) == 32 && _Alignof(gm_tsgq22mtkrem9) == 4 && offsetof(gm_tsgq22mtkrem9, f0) == 0 && offsetof(gm_tsgq22mtkrem9, f1) == 12 && offsetof(gm_tsgq22mtkrem9, f2) == 20 && offsetof(gm_tsgq22mtkrem9, f3) == 24 && offsetof(gm_tsgq22mtkrem9, f4) == 28, "layout of `(op: Builtin, t: IntW, r: u32, a: u32, b: u32)`");
_Static_assert(sizeof(gm_tte9vgf6noic9) == 48 && _Alignof(gm_tte9vgf6noic9) == 8 && offsetof(gm_tte9vgf6noic9, f0) == 0 && offsetof(gm_tte9vgf6noic9, f1) == 8, "layout of `Installed`");
_Static_assert(sizeof(gm_t934k1j7u70ct) == 48 && _Alignof(gm_t934k1j7u70ct) == 8 && offsetof(gm_t934k1j7u70ct, f0) == 0 && offsetof(gm_t934k1j7u70ct, f1) == 8, "layout of `MemError![]u8`");
_Static_assert(sizeof(gm_tjsm4kosd5pev) == 112 && _Alignof(gm_tjsm4kosd5pev) == 8 && offsetof(gm_tjsm4kosd5pev, f0) == 0 && offsetof(gm_tjsm4kosd5pev, f1) == 8 && offsetof(gm_tjsm4kosd5pev, f2) == 32 && offsetof(gm_tjsm4kosd5pev, f3) == 80 && offsetof(gm_tjsm4kosd5pev, f4) == 88 && offsetof(gm_tjsm4kosd5pev, f5) == 96 && offsetof(gm_tjsm4kosd5pev, f6) == 104, "layout of `CtxNode`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_aligned_q6sor4h {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_arith32_nhlqegp {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_arith64_1qgkhf2 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_bounds_trap_8kujpqq {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_conv_word_5728l0l {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_effect_name_prpp0ip {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_2p7d2kv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8othtri_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d3uqusp_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_end_frame_cetr4jh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fat_pnqciib {
    gm_frame h;
    void * ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_addr_odbbf6a {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_fn_info_hocist4 {
    gm_frame h;
    void * ret;
};
struct gm_fr_format_1amnh72 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2hd15t9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3pa9rer {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5mel2nn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e1vik51 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jr8ev5r {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_k34396d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l7c15sv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ms0imbl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_r6pm0oj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_frame_of_dgl92on {
    gm_frame h;
    void * ret;
};
struct gm_fr_func_ene90ss {
    gm_frame h;
    void * ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_handler_decl_ho6a0td {
    gm_frame h;
    void * ret;
};
struct gm_fr_handler_lit_bhej41i {
    gm_frame h;
    void * ret;
};
struct gm_fr_in_store_irkskh4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_int_to_f64_apv3sst {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_local_addr_o51qq3k {
    gm_frame h;
    gm_t833u93mr4iob ret;
};
struct gm_fr_mark_kpppm1j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_mask64_vvoc1f6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_mem_trap_ecogko0 {
    gm_frame h;
    gm_tpekhfs32op0f l2; /* e */
    gm_t76123gfet73g ret;
};
struct gm_fr_new_frame_vgm56mt {
    gm_frame h;
    void * ret;
};
struct gm_fr_pop_bmhfk7r {
    gm_frame h;
    gm_tjq95nkjmop62 ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_afk8dfq_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_rluch9r {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t8up8j4_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_ptr_188p3mm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_u64_irp77r2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_read_u6r4vns {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
struct gm_fr_regrow_0ui7njc_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_bslikk9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_u824ov8_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_release_jn5kqdi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sext_g6f00aa {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_shl_fast_t4v008q {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_shr_fast_a85963d {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_slice_trap_mi62rj9 {
    gm_frame h;
    gm_t76123gfet73g ret;
};
struct gm_fr_slot_d_q5v1jqa {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_st_rd_pllmvg8 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_st_wr_lfidc38 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_stack_position_cf6599d {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_truncate_j7f0pmi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_vm_builtin_hhh2ek5 {
    gm_frame h;
    gm_t4d1ka1c3gdt5 l9; /* fixed */
    gm_tcfa6l7reoosn ret;
    gm_b0_1 w0;
};
struct gm_fr_vm_call_4qtucni {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_call_value_1i7jpa4 {
    gm_frame h;
    gm_tddtjfggdat0d l11; /* sig */
    gm_tjsm4kosd5pev l20; /* node */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_cx_leave_jf4mqal {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_cx_restore_2jns8vt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_dest_oijke4d {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_vm_direct_ohkr6nl {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_vm_flow_ihcr2gm {
    gm_frame h;
    gm_t98k64j4g45rk l14; /* lp */
    gm_t833u93mr4iob ret;
};
struct gm_fr_vm_framed_2rvc146 {
    gm_frame h;
    gm_tte9vgf6noic9 l37; /* inst */
    gm_t833u93mr4iob ret;
};
struct gm_fr_vm_free_3sul3fv {
    gm_frame h;
    gm_t06kd2nmcgb3u l73; /* x */
    gm_tpekhfs32op0f l87; /* e */
    gm_tpekhfs32op0f l91; /* e */
    gm_t1lvkimu9u0hv l93; /* x */
    gm_tpekhfs32op0f l96; /* e */
    gm_thbsr19fadfjo l98; /* x */
    gm_tpekhfs32op0f l101; /* e */
    gm_tdi0t3ilv4peg l103; /* x */
    gm_tpekhfs32op0f l104; /* e */
    gm_tdqpbd1b4j0lu l106; /* x */
    gm_tpekhfs32op0f l107; /* e */
    gm_tknqtkodnrrqf l122; /* x */
    gm_td7fbab3thbb2 l135; /* x */
    gm_t833u93mr4iob ret;
};
struct gm_fr_vm_free_other_8bhonka {
    gm_frame h;
    gm_thaddei6om6bp l6; /* x */
    gm_t9ka92sj5labh l7; /* x */
    gm_tpekhfs32op0f l39; /* e */
    gm_tpekhfs32op0f l42; /* e */
    gm_trqfvmjtt4sij l52; /* out */
    gm_t833u93mr4iob ret;
};
struct gm_fr_vm_invoke_lblrnek {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_local_at_onhr3gn {
    gm_frame h;
    gm_t833u93mr4iob ret;
};
struct gm_fr_vm_perform_s5bnoeo {
    gm_frame h;
    gm_tf4r0415i49d1 l8; /* x */
    gm_tf4r0415i49d1 l9; /* x */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_put_args_80mc3gd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_vm_return_qeo1dqj {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_set_local_at_5s1ie5c {
    gm_frame h;
    gm_tpekhfs32op0f l9; /* e */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_set_upvar_at_1tld6eo {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_sub_uskpr78 {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_unwind_vjclrtt {
    gm_frame h;
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_vm_upvar_at_ss4bvoh {
    gm_frame h;
    gm_t833u93mr4iob ret;
};
struct gm_fr_vm_with_decl_6uvg7c8 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_word_eq_8jc0uot {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_word_less_l13biee {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_wr_word_npte9fs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_view_pebit6h {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) void * gm_f_alloc_frame_31ks03n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_apply_builtin_41dffti(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_t88rcucg1b7uk a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6, gm_b16_8 a7);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith32_nhlqegp(uint8_t a0, uint8_t a1, uint8_t a2, uint32_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith64_1qgkhf2(uint8_t a0, uint8_t a1, uint8_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) gm_ts6oqppjh0ba3 gm_f_arith_op_90c7mvs(uint8_t a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) uint64_t gm_f_bit_word_7ae821g(gm_t15hmfia7l7vj a0, gm_csfd6et11lk21p a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_bounds_trap_8kujpqq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_call_missing_5ejgl53(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) int32_t gm_f_cmp_ref_8ntrqll(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_const_addr_heqn3dl(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_conv_word_5728l0l(gm_t15hmfia7l7vj a0, gm_csfd6et11lk21p a1, gm_csfd6et11lk21p a2, uint64_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8othtri_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d3uqusp_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_end_frame_cetr4jh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b0_1 gm_f_end_frame_slow_mnbcrps(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_enter_maqkh2o(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint32_t a2, void * a3, gm_b16_8 a4, void * a5, uint32_t a6, const void * a7, uint8_t a8, gm_b16_8 a9);
__attribute__((aligned(4))) uint8_t gm_f_errdefers_run_kn2msce(void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_fault_u31b92l(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
__attribute__((aligned(4))) uint32_t gm_f_find_ctx_1elkgc2(void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) uint64_t gm_f_float_op_osevuqr(gm_ts6oqppjh0ba3 a0, uint8_t a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_fn_from_addr_7a6bpqd(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fn_info_hocist4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hd15t9(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3pa9rer(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5mel2nn(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_cp3hiv2(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1vik51(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jr8ev5r(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k34396d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7c15sv(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ms0imbl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r6pm0oj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_format_value_vmle7qr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, uint8_t a4);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_vepf78n(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint32_t gm_f_frame_handle_k12gn88(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void * gm_f_frame_of_dgl92on(void * a0, uint64_t a1);
__attribute__((aligned(4))) void * gm_f_frame_up_ghkkuqg(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_free_ggsg0cj_sb9n84p(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_func_27r26el(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_func_ene90ss(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_gen_up_6h27fuu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3, void * a4);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_global_addr_9an4270(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b0_1 gm_f_grow_mem_buf_930r21a(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
inline __attribute__((aligned(4))) void * gm_f_handler_decl_ho6a0td(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_handler_lit_bhej41i(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_in_store_irkskh4(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint64_t gm_f_int_conv_rqdvurn(gm_t15hmfia7l7vj a0, gm_csfd6et11lk21p a1, gm_csfd6et11lk21p a2, uint64_t a3);
inline __attribute__((aligned(4))) uint64_t gm_f_int_to_f64_apv3sst(uint8_t a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_int_un_sm4tv7d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_ttovhfee8mf28 a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) void gm_f_int_word_ll0f7kf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, gm_ttovhfee8mf28 a2, gm_ttovhfee8mf28 a3, uint64_t a4, uint64_t a5, void * a6);
__attribute__((aligned(4))) uint8_t gm_f_is_ctl_j1i86ke(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_word_ud3iuha(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_local_addr_o51qq3k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_local_alloc_qm9q4fo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_f96auc0(void *env, gm_node *cx, gm_node *inst, uint64_t a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) __attribute__((noinline)) void * gm_f_make_fn_info_4dk91jl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_mem_message_e0go901(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_memory_builtin_9s47dk8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_new_frame_vgm56mt(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, void * a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_perform_4kn6797(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2, void * a3, uint32_t a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_bmhfk7r(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_pop_ctx_jivp36j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_afk8dfq_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_push_ctx_1rv0jgf(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, const void * a3, uint64_t a4, uint32_t a5, void * a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t8up8j4_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9d4sf0vqn7dt a1);
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_slice_ko14loi(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) void gm_f_put_word_tfn443i(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_read_string_ttuk4gr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0ui7njc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_u824ov8_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_payload_pb2hcmh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_tgglga8ro3isc gm_f_res_types_pg7rvck(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_set_local_ug1vgfu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_sext_g6f00aa(uint64_t a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_shl_fast_t4v008q(gm_csfd6et11lk21p a0, gm_csfd6et11lk21p a1, uint8_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_shr_fast_a85963d(gm_csfd6et11lk21p a0, gm_csfd6et11lk21p a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_slice_trap_mi62rj9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint64_t a3, gm_tf5srh4mp4b3i a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slot_d_q5v1jqa(void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_st_rd_pllmvg8(void * a0, void * a1, uint64_t a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st_wr_lfidc38(void * a0, void * a1, uint64_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_stack_position_cf6599d(void);
__attribute__((aligned(4))) void gm_f_store_at_ktabiji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_string_literal_337m6cd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_sys_run_2vqjo3u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_thread_op_pfli7b1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t9qkh0rsooc8d a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_tick_6bsfu3n(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_up_get_n03r5d3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) void gm_f_up_put_9i85d76(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, void * a5);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_vm_builtin_hhh2ek5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tj2m9dbh1ekv6 a2, void * a3, void * a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_vm_call_4qtucni(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, uint32_t a3, gm_b16_8 a4, gm_tj2m9dbh1ekv6 a5, void * a6, void * a7, gm_b16_8 a8);
__attribute__((aligned(4))) void gm_f_vm_call_value_1i7jpa4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, uint32_t a3, void * a4, gm_b16_8 a5, gm_tj2m9dbh1ekv6 a6, void * a7, void * a8, gm_b16_8 a9);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_vm_cx_leave_jf4mqal(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_vm_cx_restore_2jns8vt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_vm_dest_oijke4d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1, uint8_t a2, void * a3, void * a4, gm_b16_8 a5, gm_b16_8 a6);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_vm_direct_ohkr6nl(void * a0, void * a1, gm_tj2m9dbh1ekv6 a2, void * a3);
__attribute__((aligned(4))) void gm_f_vm_exit_518ppgp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_vm_flow_ihcr2gm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, void * a4, void * a5, const void * a6);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_framed_2rvc146(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_free_3sul3fv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, uint64_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_free_other_8bhonka(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, uint64_t a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_vm_gen_qp72g0e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, void * a4);
__attribute__((aligned(4))) void gm_f_vm_hidden_addr_h90v4bj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_vm_invoke_lblrnek(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, void * a3, uint32_t a4, const void * a5, uint8_t a6, const void * a7, gm_b16_8 a8, gm_tj2m9dbh1ekv6 a9, void * a10, void * a11, gm_b16_8 a12);
__attribute__((aligned(4))) void gm_f_vm_local_at_onhr3gn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, void * a6);
__attribute__((aligned(4))) void gm_f_vm_perform_s5bnoeo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tj2m9dbh1ekv6 a4, void * a5, void * a6, gm_b16_8 a7);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_put_args_80mc3gd(void * a0, void * a1, uint64_t a2, gm_b16_8 a3, void * a4, gm_b16_8 a5);
__attribute__((aligned(4))) void gm_f_vm_return_qeo1dqj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, uint32_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_vm_run_j1mlbuk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_vm_set_local_at_5s1ie5c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint64_t a6, void * a7);
__attribute__((aligned(4))) void gm_f_vm_set_upvar_at_1tld6eo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint64_t a7, void * a8);
inline __attribute__((aligned(4))) void gm_f_vm_sub_uskpr78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2);
__attribute__((aligned(4))) void gm_f_vm_unwind_vjclrtt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_vm_upvar_at_ss4bvoh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, void * a7);
__attribute__((aligned(4))) uint32_t gm_f_vm_with_decl_6uvg7c8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, uint32_t a4, uint32_t a5, uint32_t a6);
__attribute__((aligned(4))) void gm_f_vm_with_on_t2rnhma(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2, void * a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_word_eq_8jc0uot(gm_tmn7n0n9raou5 a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_word_less_l13biee(gm_ts6oqppjh0ba3 a0, gm_tmn7n0n9raou5 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) uint64_t gm_f_word_o2rcrhs(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_write_view_pebit6h(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
extern uint64_t gm_x_gm_stack_position_vhi1ku1(void) __asm__(GM_SYM("gm_stack_position"));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern void *const gm_hdc8vom6of5j[];
extern const gm_k5rtoqc4emp_t gm_k5rtoqc4emp[1] __attribute__((aligned(8)));
extern const gm_khll001s0sb_t gm_khll001s0sb[1] __attribute__((aligned(8)));
extern const uint8_t gm_s108thc59vc7u[37];
extern const uint8_t gm_s13hosdv3k3g6[21];
extern const uint8_t gm_s3p4vlg0qjpu0[46];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s5dhdddu73608[25];
extern const uint8_t gm_s5i05gtdgdefb[42];
extern const uint8_t gm_s63e7t279sbjq[47];
extern const uint8_t gm_sac01n562d8ve[59];
extern const uint8_t gm_sco971hnpq7nk[49];
extern const uint8_t gm_sd5r0412dj6fb[15];
extern const uint8_t gm_sdgcpos3mblup[37];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_sg0tidc1tpl0e[33];
extern const uint8_t gm_sg6iftc6c3tph[47];
extern const uint8_t gm_spi8n2atkg603[17];
extern const uint8_t gm_sq5khm5l62ens[37];
extern const uint8_t gm_sqnu8fg3ikbeg[35];
extern const uint8_t gm_sqofr58g480ri[39];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6hq50r4rk7e6[];
extern const char gm_src7nelggmsos42[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srch12rfrebvus5[];
extern const char gm_srckqas99ada0fa[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcq7ohh8h77bn7[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srct41kcig385p4[];
extern const uint8_t gm_ssdq5556n77en[42];
extern const uint8_t gm_su0q4q446mvpj[30];
extern const uint8_t gm_su88ia0hdam4d[66];
extern const gm_tmpl gm_tpl29pahnav2feq;
extern const gm_tmpl gm_tpl4isjs1bg9fhg;
extern const gm_tmpl gm_tpl9uslg4i3oo2s;
extern const gm_tmpl gm_tplfvv1qe6os0le;
extern const gm_tmpl gm_tpljbco1er3agg5;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplmm8hld32929h;
extern const gm_tmpl gm_tplt9o3qfo5dqct;
extern const gm_tmpl gm_tplu76evoc63de2;
extern const gm_tmpl gm_tplv05t19d54qoj;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_aligned_q6sor4h F;
    uint64_t gm_l0; /* addr */
    uint64_t gm_l1; /* align */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 <= ((uint64_t)1ULL));
    if (t3) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    uint64_t t4 = gm_l1;
    uint64_t t5 = gm_l1;
    uint64_t x8 = t5;
    uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 17);
    uint64_t t9 = r6;
    uint64_t t10 = (uint64_t)(t4 & t9);
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        uint64_t t12 = gm_l0;
        uint64_t t13 = gm_l1;
        uint64_t x16 = t13;
        uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
        if (o15) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 50);
        uint64_t t17 = r14;
        uint64_t t18 = (uint64_t)(t12 & t17);
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        F.ret = t19;
        goto gm_fret;
    }
    uint64_t t20 = gm_l0;
    uint64_t t21 = gm_l1;
    if (t21 == 0) gm_trap("division by zero", gm_srcq7ohh8h77bn7, 201, 5);
    uint64_t t22 = (uint64_t)(t20 % t21);
    uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith32_nhlqegp(uint8_t a0, uint8_t a1, uint8_t a2, uint32_t a3, uint64_t a4, uint64_t a5) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arith32_nhlqegp F;
    uint8_t gm_l0; /* op */
    uint8_t gm_l1; /* signed */
    uint8_t gm_l2; /* wrap */
    uint32_t gm_l3; /* bits */
    uint64_t gm_l4; /* p */
    uint64_t gm_l5; /* q */
    uint64_t gm_l6; /* mask */
    int64_t gm_l7; /* x */
    int64_t gm_l8; /* y */
    int64_t gm_l9; /* v */
    uint64_t gm_l10; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 531u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    int64_t gm_l11;
    uint64_t gm_l12;
    uint8_t gm_l13;
    uint32_t t6 = gm_l3;
    uint64_t t7 = gm_f_mask64_vvoc1f6(t6);
    gm_l6 = t7;
    uint8_t t8 = gm_l1;
    if (t8) {
        uint64_t t9 = gm_l4;
        uint32_t t10 = gm_l3;
        int64_t t11 = gm_f_sext_g6f00aa(t9, t10);
        gm_l7 = t11;
        uint64_t t12 = gm_l5;
        uint32_t t13 = gm_l3;
        int64_t t14 = gm_f_sext_g6f00aa(t12, t13);
        gm_l8 = t14;
        uint8_t t15 = gm_l0;
        uint8_t t16 = ((t15 == ((uint8_t)0ULL)));
        if (t16) {
            int64_t t17 = gm_l7;
            int64_t t18 = gm_l8;
            int64_t t19 = (int64_t)((uint64_t)t17 + (uint64_t)t18);
            gm_l9 = t19;
        } else {
            uint8_t t20 = gm_l0;
            uint8_t t21 = ((t20 == ((uint8_t)1ULL)));
            if (t21) {
                int64_t t22 = gm_l7;
                int64_t t23 = gm_l8;
                int64_t t24 = (int64_t)((uint64_t)t22 - (uint64_t)t23);
                gm_l11 = t24;
            } else {
                int64_t t25 = gm_l7;
                int64_t t26 = gm_l8;
                int64_t t27 = (int64_t)((uint64_t)t25 * (uint64_t)t26);
                gm_l11 = t27;
            }
            int64_t t28 = gm_l11;
            gm_l9 = t28;
        }
        {
            {
                uint8_t t29 = gm_l2;
                uint8_t t30 = (uint8_t)!t29;
                if (!t30) {
                    goto gm_lb2;
                }
                int64_t t31 = gm_l9;
                uint64_t t32;
                memset(&t32, 0, sizeof t32); memcpy(&t32, ((uint8_t *)&t31), sizeof t32 < 8 ? sizeof t32 : 8);
                uint32_t t33 = gm_l3;
                int64_t t34 = gm_f_sext_g6f00aa(t32, t33);
                int64_t t35 = gm_l9;
                uint8_t t36 = (!(t34 == t35));
                if (!t36) {
                    goto gm_lb2;
                }
                gm_tf5srh4mp4b3i t37;
                memset(&t37, 0, sizeof t37);
                F.ret = t37;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        int64_t t38 = gm_l9;
        uint64_t t39;
        memset(&t39, 0, sizeof t39); memcpy(&t39, ((uint8_t *)&t38), sizeof t39 < 8 ? sizeof t39 : 8);
        uint64_t t40 = gm_l6;
        uint64_t t41 = (uint64_t)(t39 & t40);
        gm_tf5srh4mp4b3i t42;
        GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t42 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t42), t41);
        ((uint8_t *)&t42)[8] = 1;
        F.ret = t42;
        goto gm_fret;
    }
    uint8_t t43 = gm_l0;
    uint8_t t44 = ((t43 == ((uint8_t)0ULL)));
    if (t44) {
        uint64_t t45 = gm_l4;
        uint64_t t46 = gm_l5;
        uint64_t t47 = (uint64_t)((uint64_t)t45 + (uint64_t)t46);
        gm_l10 = t47;
    } else {
        uint8_t t48 = gm_l0;
        uint8_t t49 = ((t48 == ((uint8_t)1ULL)));
        if (t49) {
            uint64_t t50 = gm_l4;
            uint64_t t51 = gm_l5;
            uint64_t t52 = (uint64_t)((uint64_t)t50 - (uint64_t)t51);
            gm_l12 = t52;
        } else {
            uint64_t t53 = gm_l4;
            uint64_t t54 = gm_l5;
            uint64_t t55 = (uint64_t)((uint64_t)t53 * (uint64_t)t54);
            gm_l12 = t55;
        }
        uint64_t t56 = gm_l12;
        gm_l10 = t56;
    }
    {
        {
            uint8_t t57 = gm_l2;
            uint8_t t58 = (uint8_t)!t57;
            if (!t58) {
                goto gm_lb4;
            }
            uint8_t t59 = gm_l0;
            uint8_t t60 = ((t59 == ((uint8_t)1ULL)));
            if (t60) {
                uint64_t t61 = gm_l4;
                uint64_t t62 = gm_l5;
                uint8_t t63 = (t61 < t62);
                gm_l13 = t63;
            } else {
                uint64_t t64 = gm_l10;
                uint64_t t65 = gm_l6;
                uint8_t t66 = (t64 > t65);
                gm_l13 = t66;
            }
            uint8_t t67 = gm_l13;
            if (!t67) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t68;
            memset(&t68, 0, sizeof t68);
            F.ret = t68;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint64_t t69 = gm_l10;
    uint64_t t70 = gm_l6;
    uint64_t t71 = (uint64_t)(t69 & t70);
    gm_tf5srh4mp4b3i t72;
    GM_ST(uint8_t, (uint8_t *)&t72 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t72 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t72 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t72), t71);
    ((uint8_t *)&t72)[8] = 1;
    F.ret = t72;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_arith64_1qgkhf2(uint8_t a0, uint8_t a1, uint8_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arith64_1qgkhf2 F;
    uint8_t gm_l0; /* op */
    uint8_t gm_l1; /* signed */
    uint8_t gm_l2; /* wrap */
    uint64_t gm_l3; /* p */
    uint64_t gm_l4; /* q */
    int64_t gm_l5; /* x */
    int64_t gm_l6; /* y */
    gm_t913bb735pvt5 gm_l7; /* v */
    int64_t gm_l8; /* w */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_t913bb735pvt5 gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    gm_tf5srh4mp4b3i gm_l13;
    uint8_t t2 = gm_l2;
    if (t2) {
        uint8_t t3 = gm_l0;
        uint8_t t4 = ((t3 == ((uint8_t)0ULL)));
        if (t4) {
            uint64_t t5 = gm_l3;
            uint64_t t6 = gm_l4;
            uint64_t t7 = (uint64_t)((uint64_t)t5 + (uint64_t)t6);
            gm_tf5srh4mp4b3i t8;
            GM_ST(uint8_t, (uint8_t *)&t8 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t8 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t8 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t8), t7);
            ((uint8_t *)&t8)[8] = 1;
            gm_l9 = t8;
        } else {
            uint8_t t9 = gm_l0;
            uint8_t t10 = ((t9 == ((uint8_t)1ULL)));
            if (t10) {
                uint64_t t11 = gm_l3;
                uint64_t t12 = gm_l4;
                uint64_t t13 = (uint64_t)((uint64_t)t11 - (uint64_t)t12);
                gm_tf5srh4mp4b3i t14;
                GM_ST(uint8_t, (uint8_t *)&t14 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t14 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t14 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t14), t13);
                ((uint8_t *)&t14)[8] = 1;
                gm_l10 = t14;
            } else {
                uint64_t t15 = gm_l3;
                uint64_t t16 = gm_l4;
                uint64_t t17 = (uint64_t)((uint64_t)t15 * (uint64_t)t16);
                gm_tf5srh4mp4b3i t18;
                GM_ST(uint8_t, (uint8_t *)&t18 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t18 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t18 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t18), t17);
                ((uint8_t *)&t18)[8] = 1;
                gm_l10 = t18;
            }
            gm_tf5srh4mp4b3i t19 = gm_l10;
            gm_l9 = t19;
        }
        gm_tf5srh4mp4b3i t20 = gm_l9;
        F.ret = t20;
        goto gm_fret;
    }
    uint8_t t21 = gm_l1;
    if (t21) {
        uint64_t t22 = gm_l3;
        int64_t t23;
        memset(&t23, 0, sizeof t23); memcpy(&t23, ((uint8_t *)&t22), sizeof t23 < 8 ? sizeof t23 : 8);
        gm_l5 = t23;
        uint64_t t24 = gm_l4;
        int64_t t25;
        memset(&t25, 0, sizeof t25); memcpy(&t25, ((uint8_t *)&t24), sizeof t25 < 8 ? sizeof t25 : 8);
        gm_l6 = t25;
        uint8_t t26 = gm_l0;
        uint8_t t27 = ((t26 == ((uint8_t)0ULL)));
        if (t27) {
            int64_t t28 = gm_l5;
            int64_t t29 = gm_l6;
            int64_t r30; bool o31 = __builtin_add_overflow(t28, t29, &r30);
            gm_t913bb735pvt5 t32;
            if (o31) {
            gm_t913bb735pvt5 t33;
            memset(&t33, 0, sizeof t33);
                t32 = t33;
            } else {
            int64_t t34 = r30;
            gm_t913bb735pvt5 t35;
            GM_ST(uint8_t, (uint8_t *)&t35 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t35 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t35 + 12, 0);
            GM_ST(int64_t, ((uint8_t *)&t35), t34);
            ((uint8_t *)&t35)[8] = 1;
                t32 = t35;
            }
            gm_l7 = t32;
        } else {
            uint8_t t36 = gm_l0;
            uint8_t t37 = ((t36 == ((uint8_t)1ULL)));
            if (t37) {
                int64_t t38 = gm_l5;
                int64_t t39 = gm_l6;
                int64_t r40; bool o41 = __builtin_sub_overflow(t38, t39, &r40);
                gm_t913bb735pvt5 t42;
                if (o41) {
                gm_t913bb735pvt5 t43;
                memset(&t43, 0, sizeof t43);
                    t42 = t43;
                } else {
                int64_t t44 = r40;
                gm_t913bb735pvt5 t45;
                GM_ST(uint8_t, (uint8_t *)&t45 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t45 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t45 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t45), t44);
                ((uint8_t *)&t45)[8] = 1;
                    t42 = t45;
                }
                gm_l11 = t42;
            } else {
                int64_t t46 = gm_l5;
                int64_t t47 = gm_l6;
                int64_t r48; bool o49 = __builtin_mul_overflow(t46, t47, &r48);
                gm_t913bb735pvt5 t50;
                if (o49) {
                gm_t913bb735pvt5 t51;
                memset(&t51, 0, sizeof t51);
                    t50 = t51;
                } else {
                int64_t t52 = r48;
                gm_t913bb735pvt5 t53;
                GM_ST(uint8_t, (uint8_t *)&t53 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t53 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t53 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t53), t52);
                ((uint8_t *)&t53)[8] = 1;
                    t50 = t53;
                }
                gm_l11 = t50;
            }
            gm_t913bb735pvt5 t54 = gm_l11;
            gm_l7 = t54;
        }
        uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
        if (t55) {
            int64_t t56 = GM_LD(int64_t, ((uint8_t *)&gm_l7));
            gm_l8 = t56;
        } else {
            gm_tf5srh4mp4b3i t57;
            memset(&t57, 0, sizeof t57);
            F.ret = t57;
            goto gm_fret;
        }
        int64_t t58 = gm_l8;
        uint64_t t59;
        memset(&t59, 0, sizeof t59); memcpy(&t59, ((uint8_t *)&t58), sizeof t59 < 8 ? sizeof t59 : 8);
        gm_tf5srh4mp4b3i t60;
        GM_ST(uint8_t, (uint8_t *)&t60 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t60 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t60 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t60), t59);
        ((uint8_t *)&t60)[8] = 1;
        F.ret = t60;
        goto gm_fret;
    }
    uint8_t t61 = gm_l0;
    uint8_t t62 = ((t61 == ((uint8_t)0ULL)));
    if (t62) {
        uint64_t t63 = gm_l3;
        uint64_t t64 = gm_l4;
        uint64_t r65; bool o66 = __builtin_add_overflow(t63, t64, &r65);
        gm_tf5srh4mp4b3i t67;
        if (o66) {
        gm_tf5srh4mp4b3i t68;
        memset(&t68, 0, sizeof t68);
            t67 = t68;
        } else {
        uint64_t t69 = r65;
        gm_tf5srh4mp4b3i t70;
        GM_ST(uint8_t, (uint8_t *)&t70 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t70 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t70 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t70), t69);
        ((uint8_t *)&t70)[8] = 1;
            t67 = t70;
        }
        gm_l12 = t67;
    } else {
        uint8_t t71 = gm_l0;
        uint8_t t72 = ((t71 == ((uint8_t)1ULL)));
        if (t72) {
            uint64_t t73 = gm_l3;
            uint64_t t74 = gm_l4;
            uint64_t x77 = t73;
            uint64_t r75 = (uint64_t)(x77 - t74); bool o76 = r75 > x77;
            gm_tf5srh4mp4b3i t78;
            if (o76) {
            gm_tf5srh4mp4b3i t79;
            memset(&t79, 0, sizeof t79);
                t78 = t79;
            } else {
            uint64_t t80 = r75;
            gm_tf5srh4mp4b3i t81;
            GM_ST(uint8_t, (uint8_t *)&t81 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t81 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t81 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t81), t80);
            ((uint8_t *)&t81)[8] = 1;
                t78 = t81;
            }
            gm_l13 = t78;
        } else {
            uint64_t t82 = gm_l3;
            uint64_t t83 = gm_l4;
            uint64_t r84; bool o85 = __builtin_mul_overflow(t82, t83, &r84);
            gm_tf5srh4mp4b3i t86;
            if (o85) {
            gm_tf5srh4mp4b3i t87;
            memset(&t87, 0, sizeof t87);
                t86 = t87;
            } else {
            uint64_t t88 = r84;
            gm_tf5srh4mp4b3i t89;
            GM_ST(uint8_t, (uint8_t *)&t89 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t89 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t89 + 12, 0);
            GM_ST(uint64_t, ((uint8_t *)&t89), t88);
            ((uint8_t *)&t89)[8] = 1;
                t86 = t89;
            }
            gm_l13 = t86;
        }
        gm_tf5srh4mp4b3i t90 = gm_l13;
        gm_l12 = t90;
    }
    gm_tf5srh4mp4b3i t91 = gm_l12;
    F.ret = t91;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 60, 70);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t2cmv53p8kr8d t4;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t4 + 0), t3);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_conv_word_5728l0l(gm_t15hmfia7l7vj a0, gm_csfd6et11lk21p a1, gm_csfd6et11lk21p a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_conv_word_5728l0l F;
    gm_t15hmfia7l7vj gm_l0; /* op */
    gm_ttovhfee8mf28 gm_l1; /* from */
    gm_ttovhfee8mf28 gm_l2; /* to */
    uint64_t gm_l3; /* v */
    uint64_t gm_l4; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 195u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_ttovhfee8mf28, a1);
    gm_l2 = GM_CONV(gm_ttovhfee8mf28, a2);
    gm_l3 = a3;
    gm_t15hmfia7l7vj t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)7ULL)));
    gm_t15hmfia7l7vj t5;
    GM_ST(uint8_t, (uint8_t *)&t5 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t5 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&t5 + 8, 0);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)7ULL));
    if (t4) {
        gm_t15hmfia7l7vj t6 = gm_l0;
        gm_ttovhfee8mf28 t7 = gm_l1;
        gm_ttovhfee8mf28 t8 = gm_l2;
        uint64_t t9 = gm_l3;
        uint64_t t10 = gm_f_int_conv_rqdvurn(t6, GM_CONV(gm_csfd6et11lk21p, t7), GM_CONV(gm_csfd6et11lk21p, t8), t9);
        F.ret = t10;
        goto gm_fret;
    }
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
    if (t11) {
        uint64_t t12 = gm_l3;
        uint32_t t13 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
        int64_t t14 = gm_f_sext_g6f00aa(t12, t13);
        uint64_t t15;
        memset(&t15, 0, sizeof t15); memcpy(&t15, ((uint8_t *)&t14), sizeof t15 < 8 ? sizeof t15 : 8);
        gm_l4 = t15;
    } else {
        uint64_t t16 = gm_l3;
        gm_l4 = t16;
    }
    uint64_t t17 = gm_l4;
    uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
    uint64_t t19 = gm_f_mask64_vvoc1f6(t18);
    uint64_t t20 = (uint64_t)(t17 & t19);
    F.ret = t20;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_copy_from_f7j6p05 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* src */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t4 = ((t2 == t3));
        if (t4) {
        } else {
            gm_b16_8 t5;
            GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqofr58g480ri));
            GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(38));
            { gm_buf mb = {0}; size_t ml = GM_LD(uintptr_t, ((uint8_t *)&t5) + 8); const uint8_t *mp = GM_LD(void *, ((uint8_t *)&t5)); if (ml == 16 && memcmp(mp, "assertion failed", 16) == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, "assertion failed: ", 18); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, gm_srcc24pnihhgkug, 24, 5); }
        }
    }
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_effect_name_prpp0ip(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_effect_name_prpp0ip F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 216));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 216) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 299, 62);
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t3) + (uintptr_t)t5 * 16));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_2p7d2kv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_2p7d2kv F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8othtri_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8othtri_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d3uqusp_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_d3uqusp_2 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_end_frame_cetr4jh(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_end_frame_cetr4jh F;
    void * gm_l0; /* m */
    void * gm_l1; /* fr */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    void * t2 = gm_l1;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 96) + 8));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    if (t4) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t5 = gm_l1;
        uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 136) + 8));
        uint8_t t7 = (t6 > ((uint64_t)0ULL));
        gm_l4 = t7;
    }
    uint8_t t8 = gm_l4;
    if (t8) {
        gm_l3 = ((uint8_t)1);
    } else {
        void * t9 = gm_l1;
        uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t9) + 8));
        uint8_t t11 = (!(t10 == ((uint32_t)0ULL)));
        gm_l3 = t11;
    }
    uint8_t t12 = gm_l3;
    if (t12) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t13 = gm_l0;
        uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t13) + 432));
        uint8_t t15 = (t14 >= ((uint32_t)256ULL));
        gm_l2 = t15;
    }
    uint8_t t16 = gm_l2;
    if (t16) {
        void * t17 = gm_l0;
        void * t18 = gm_l1;
        gm_b0_1 t19 = gm_f_end_frame_slow_mnbcrps((void *)NULL, cx, NULL, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t20 = gm_l1;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 424));
    GM_ST(void *, (((uint8_t *)t20) + 208), t22);
    void * t23 = gm_l0;
    void * t24 = gm_l1;
    GM_ST(void *, (((uint8_t *)t23) + 424), t24);
    void * t25 = gm_l0;
    void * t26 = gm_l0;
    uint32_t t27 = GM_LD(uint32_t, (((uint8_t *)t26) + 432));
    uint32_t r28; bool o29 = __builtin_add_overflow(t27, ((uint32_t)1ULL), &r28);
    if (o29) gm_trap("integer overflow in `+`", gm_src6hq50r4rk7e6, 152, 5);
    uint32_t t30 = r28;
    GM_ST(uint32_t, (((uint8_t *)t25) + 432), t30);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fat_pnqciib(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fat_pnqciib F;
    void * gm_l0; /* regs */
    uint64_t gm_l1; /* o */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = t2;
    uint64_t t4 = gm_l1;
    void * t5 = (void *)(((uint8_t *)t3) + (uintptr_t)t4 * 1);
    void * t6 = t5;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fill_abmf5g5 F;
    gm_b16_8 gm_l0; /* s */
    uint8_t gm_l1; /* x */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = GM_LD(void *, ((uint8_t *)&gm_l0));
    gm_l2 = t7;
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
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
                        void * t13 = gm_l2;
                        uint64_t t14 = gm_l5;
                        uint8_t t15 = gm_l1;
                        GM_ST(uint8_t, (((uint8_t *)t13) + (uintptr_t)t14 * 1), t15);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcc24pnihhgkug, 18, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l4;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t17;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_addr_odbbf6a F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_mul_overflow(((uint64_t)16ULL), t3, &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_src6hq50r4rk7e6, 5, 64);
    uint64_t t6 = r4;
    uint64_t r7; bool o8 = __builtin_add_overflow(((uint64_t)4096ULL), t6, &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_src6hq50r4rk7e6, 5, 52);
    uint64_t t9 = r7;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_fn_info_hocist4(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_fn_info_hocist4 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    uint64_t gm_l2; /* i */
    void * gm_l3; /* x */
    GM_STACK_CHECK(&F, 158u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)t4;
    uint64_t t6 = gm_f_us_cuv01fp(t5);
    gm_l2 = t6;
    uint64_t t7 = gm_l2;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 608) + 8));
    uint8_t t10 = (t7 < t9);
    if (t10) {
        {
            {
                void * t11 = gm_l0;
                void * t12 = GM_LD(void *, (((uint8_t *)t11) + 608));
                uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 608) + 8));
                uint64_t t14 = gm_l2;
                if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_src6hq50r4rk7e6, 19, 17);
                uint8_t t15 = (uint8_t)(GM_LD(void *, (((uint8_t *)t12) + (uintptr_t)t14 * 8)) != 0);
                if (!t15) {
                    goto gm_lb2;
                }
                void * t16 = GM_LD(void *, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
                gm_l3 = t16;
                void * t17 = gm_l3;
                F.ret = t17;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    void * t18 = gm_l0;
    uint32_t t19 = gm_l1;
    void * t20 = gm_f_make_fn_info_4dk91jl((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1amnh72(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_1amnh72 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2hd15t9(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_2hd15t9 F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s108thc59vc7u));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplv05t19d54qoj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3pa9rer(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3pa9rer F;
    gm_tbccvikg6b96e gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s5i05gtdgdefb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_cp3hiv2((void *)NULL, cx, NULL, &(*(gm_tbccvikg6b96e *)((uint8_t *)a0)), ((void *)&gm_tpljbco1er3agg5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5mel2nn(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5mel2nn F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sac01n562d8ve));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(58));
    gm_b16_8 t3 = gm_f_format_vepf78n((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tpl29pahnav2feq), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1vik51(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_e1vik51 F;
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
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4isjs1bg9fhg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jr8ev5r(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_jr8ev5r F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg6iftc6c3tph));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplu76evoc63de2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_k34396d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_k34396d F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s63e7t279sbjq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(46));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl9uslg4i3oo2s), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l7c15sv(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_l7c15sv F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su88ia0hdam4d));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(65));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tplmm8hld32929h), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ms0imbl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ms0imbl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdgcpos3mblup));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(36));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfvv1qe6os0le), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_r6pm0oj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_r6pm0oj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5dhdddu73608));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplt9o3qfo5dqct), t3);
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
inline __attribute__((aligned(4))) void * gm_f_frame_of_dgl92on(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_frame_of_dgl92on F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* h */
    GM_STACK_CHECK_SHALLOW(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint64_t t4 = gm_l1;
        void * t5 = gm_l0;
        uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 344) + 8));
        uint64_t t7 = (uint64_t)t6;
        uint8_t t8 = (t4 > t7);
        gm_l2 = t8;
    }
    uint8_t t9 = gm_l2;
    if (t9) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 344));
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 344) + 8));
    uint64_t t13 = gm_l1;
    uint64_t x16 = t13;
    uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
    if (o15) gm_trap("integer overflow in `-`", gm_src6hq50r4rk7e6, 82, 17);
    uint64_t t17 = r14;
    uint64_t t18 = gm_f_us_cuv01fp(t17);
    if ((uintptr_t)t18 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t18, t12, gm_src6hq50r4rk7e6, 82, 5);
    void * t19 = GM_LD(void *, (((uint8_t *)t11) + (uintptr_t)t18 * 8));
    F.ret = t19;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_func_ene90ss(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_func_ene90ss F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    void * t5 = gm_f_func_27r26el((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_handler_decl_ho6a0td(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_handler_decl_ho6a0td F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 640));
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t3) + 640) + 8));
    uint32_t t6 = gm_l1;
    if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srct41kcig385p4, 131, 78);
    void * t7 = (void *)(((uint8_t *)t4) + (uintptr_t)t6 * 72);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_handler_lit_bhej41i(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_handler_lit_bhej41i F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* h */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 600));
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t3) + 600) + 8));
    uint32_t t6 = gm_l1;
    if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srct41kcig385p4, 128, 76);
    void * t7 = (void *)(((uint8_t *)t4) + (uintptr_t)t6 * 40);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_in_store_irkskh4(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_in_store_irkskh4 F;
    void * gm_l0; /* fr */
    uint64_t gm_l1; /* i */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 64));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 64) + 8));
    uint64_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src7nelggmsos42, 277, 55);
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t3) + (uintptr_t)t5 * 8));
    uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 16));
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 112));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 112) + 8));
        uint64_t t12 = gm_l1;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_src7nelggmsos42, 277, 78);
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1));
        uint8_t t14 = (uint8_t)!t13;
        gm_l2 = t14;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t15 = gm_l2;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_int_to_f64_apv3sst(uint8_t a0, uint32_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_to_f64_apv3sst F;
    uint8_t gm_l0; /* signed */
    uint32_t gm_l1; /* bits */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 106u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t gm_l3;
    uint8_t t2 = gm_l0;
    if (t2) {
        uint64_t t3 = gm_l2;
        uint32_t t4 = gm_l1;
        int64_t t5 = gm_f_sext_g6f00aa(t3, t4);
        double t6 = (double)(t5);
        uint64_t t7;
        memset(&t7, 0, sizeof t7); memcpy(&t7, ((uint8_t *)&t6), sizeof t7 < 8 ? sizeof t7 : 8);
        gm_l3 = t7;
    } else {
        uint64_t t8 = gm_l2;
        double t9 = (double)(t8);
        uint64_t t10;
        memset(&t10, 0, sizeof t10); memcpy(&t10, ((uint8_t *)&t9), sizeof t10 < 8 ? sizeof t10 : 8);
        gm_l3 = t10;
    }
    uint64_t t11 = gm_l3;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&(*(gm_tlehlk3mrhb8h *)gm_out), t4, GM_CONV(gm_csguankko4lmhd, t5));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_local_addr_o51qq3k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, void * a2, uint32_t a3) {
    struct gm_fr_local_addr_o51qq3k F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    void * gm_l2; /* fr */
    uint32_t gm_l3; /* l */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK(&F, 173u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint32_t t2 = gm_l3;
    uint64_t t3 = (uint64_t)t2;
    uint64_t t4 = gm_f_us_cuv01fp(t3);
    gm_l4 = t4;
    void * t5 = gm_l2;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 64));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 64) + 8));
    uint64_t t8 = gm_l4;
    if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_src6hq50r4rk7e6, 191, 8);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t6) + (uintptr_t)t8 * 8));
    uint8_t t10 = (!(t9 == ((uint64_t)0ULL)));
    if (t10) {
        void * t11 = gm_l2;
        void * t12 = GM_LD(void *, (((uint8_t *)t11) + 64));
        uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 64) + 8));
        uint64_t t14 = gm_l4;
        if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_src6hq50r4rk7e6, 191, 36);
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t12) + (uintptr_t)t14 * 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_tl874t2atnlh3 t17 = gm_l1;
    void * t18 = gm_l2;
    uint32_t t19 = gm_l3;
    gm_f_local_alloc_qm9q4fo((void *)&(*(gm_t833u93mr4iob *)gm_out), (void *)NULL, cx, NULL, t16, t17, t18, t19);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_csc7lc6jlkqkuq gm_f_mark_kpppm1j(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mark_kpppm1j F;
    void * gm_l0; /* m */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 288) + 40));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t4) + 288) + 48));
    gm_t2lqu8jsj511d t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t3);
    GM_ST(uint64_t, ((uint8_t *)&t6 + 8), t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
gm_fprop:
    return GM_CONV(gm_csc7lc6jlkqkuq, F.ret);
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mask64_vvoc1f6 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        gm_l1 = t4;
    } else {
        uint32_t t5 = gm_l0;
        uint64_t t6 = (uint64_t)t5;
        unsigned __int128 n7 = (unsigned __int128)t6;
        if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srch12rfrebvus5, 7, 66);
        uint64_t t8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        uint64_t t9 = (uint64_t)((uint64_t)t8 - (uint64_t)((uint64_t)1ULL));
        gm_l1 = t9;
    }
    uint64_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_mem_trap_ecogko0 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_mem_message_e0go901((void *)NULL, cx, NULL, &(*(gm_tpekhfs32op0f *)((uint8_t *)a2)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_new_frame_vgm56mt(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, void * a4, gm_b16_8 a5) {
    struct gm_fr_new_frame_vgm56mt F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* fn_id */
    void * gm_l2; /* info */
    gm_b16_8 gm_l3; /* ret */
    void * gm_l4; /* env */
    gm_b16_8 gm_l5; /* store */
    uint64_t gm_l6; /* n */
    void * gm_l7; /* fr */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    void * t2 = gm_l2;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 112) + 8));
    gm_l6 = t3;
    void * t4 = gm_l0;
    uint8_t t5 = (uint8_t)(GM_LD(void *, (((uint8_t *)t4) + 424)) != 0);
    if (t5) {
        void * t6 = GM_LD(void *, (((uint8_t *)t4) + 424));
        gm_l7 = t6;
    } else {
        void * t7 = gm_l0;
        void * t8 = gm_l2;
        gm_b16_8 t9 = gm_l3;
        void * t10 = gm_f_alloc_frame_31ks03n((void *)NULL, cx, NULL, t7, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t10;
    }
    void * t11 = gm_l0;
    void * t12 = gm_l7;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 208));
    GM_ST(void *, (((uint8_t *)t11) + 424), t13);
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)t15) + 432));
    uint32_t x19 = t16;
    uint32_t r17 = (uint32_t)(x19 - ((uint32_t)1ULL)); bool o18 = r17 > x19;
    if (o18) gm_trap("integer overflow in `-`", gm_src6hq50r4rk7e6, 93, 5);
    uint32_t t20 = r17;
    GM_ST(uint32_t, (((uint8_t *)t14) + 432), t20);
    void * t21 = gm_l7;
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 80) + 8));
    uint64_t t23 = gm_l6;
    uint8_t t24 = (t22 < t23);
    if (t24) {
        void * t25 = gm_l0;
        void * t26 = gm_l7;
        uint64_t t27 = gm_l6;
        gm_b0_1 t28 = gm_f_grow_mem_buf_930r21a((void *)NULL, cx, NULL, t25, t26, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t29 = gm_l7;
    void * t30 = gm_l7;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 80));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 80) + 8));
    uint64_t t33 = gm_l6;
    uint64_t t34 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t35 = (uintptr_t)t33;
    if (t34 > t35 || t35 > (uintptr_t)t32) gm_trap_slice(t34, t35, t32, gm_src6hq50r4rk7e6, 96, 14);
    uint64_t t36 = ((uintptr_t)t33) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t31 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
    GM_ST(gm_b16_8, (((uint8_t *)t29) + 64), t37);
    void * t38 = gm_l7;
    void * t39 = gm_l0;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 664));
    GM_ST(uint64_t, ((uint8_t *)t38), t40);
    void * t41 = gm_l7;
    uint32_t t42 = gm_l1;
    GM_ST(uint32_t, (((uint8_t *)t41) + 12), t42);
    void * t43 = gm_l7;
    void * t44 = gm_l2;
    GM_ST(void *, (((uint8_t *)t43) + 16), t44);
    void * t45 = gm_l7;
    gm_b16_8 t46 = gm_l3;
    GM_ST(gm_b16_8, (((uint8_t *)t45) + 24), t46);
    void * t47 = gm_l7;
    void * t48 = gm_l4;
    GM_ST(void *, (((uint8_t *)t47) + 40), t48);
    void * t49 = gm_l7;
    gm_b16_8 t50 = gm_l5;
    GM_ST(gm_b16_8, (((uint8_t *)t49) + 48), t50);
    void * t51 = gm_l7;
    gm_t5lf9i3n1r3co t52;
    memset(&t52, 0, sizeof t52);
    GM_ST(gm_t5lf9i3n1r3co, (((uint8_t *)t51) + 176), t52);
    void * t53 = gm_l7;
    GM_ST(uint8_t, (((uint8_t *)t53) + 200), ((uint8_t)0));
    void * t54 = gm_l0;
    void * t55 = gm_l0;
    uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 664));
    uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)1ULL), &r57);
    if (o58) gm_trap("integer overflow in `+`", gm_src6hq50r4rk7e6, 105, 5);
    uint64_t t59 = r57;
    GM_ST(uint64_t, (((uint8_t *)t54) + 664), t59);
    void * t60 = gm_l7;
    GM_ST(uint32_t, (((uint8_t *)t60) + 8), ((uint32_t)0ULL));
    void * t61 = gm_l7;
    F.ret = t61;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_bmhfk7r(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_bmhfk7r F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_tlhuadprutvd6 gm_l2; /* x */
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
        memset(&(*(gm_tjq95nkjmop62 *)gm_out), 0, sizeof (*(gm_tjq95nkjmop62 *)gm_out));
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
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t13 * 32), 32);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tlhuadprutvd6 t27 = GM_LD(gm_tlhuadprutvd6, ((uint8_t *)&gm_l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tjq95nkjmop62 *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tjq95nkjmop62 *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tjq95nkjmop62 *)gm_out) + 36, 0);
        GM_ST(gm_tlhuadprutvd6, ((uint8_t *)&(*(gm_tjq95nkjmop62 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tjq95nkjmop62 *)gm_out))[32] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_of_b77b4c9 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 104, 68);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_f_get_u64_tgpb2vh(t2, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_afk8dfq_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_afk8dfq_2 F;
    void * gm_l0; /* l */
    gm_tlhuadprutvd6 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_d3uqusp_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_0ui7njc_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rluch9r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_rluch9r F;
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
        gm_b16_8 t9 = gm_f_empty_slice_2p7d2kv();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_bslikk9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t8up8j4_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9d4sf0vqn7dt a1) {
    struct gm_fr_push_t8up8j4_2 F;
    void * gm_l0; /* l */
    gm_t9d4sf0vqn7dt gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8othtri_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_u824ov8_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t9d4sf0vqn7dt t15 = gm_l1;
    GM_ST(gm_t9d4sf0vqn7dt, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_ptr_188p3mm F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* addr */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 106, 67);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_l2;
    gm_f_put_u64_irp77r2(t2, t11, t12);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_u64_irp77r2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_l2;
        gm_f_wr_word_npte9fs(t4, t5, t6);
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        uint64_t t9 = gm_l2;
        unsigned __int128 t10 = (unsigned __int128)t9;
        gm_f_put_uint_cddin99(t7, t8, t10);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 17));
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)8ULL)));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t7, gm_srcnqtpfma6qe4a, 327, 36);
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t9 = (uint64_t)t8;
            void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t11, gm_srcnqtpfma6qe4a, 327, 49);
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t13 = (uint64_t)t12;
            unsigned __int128 n14 = (unsigned __int128)((uint64_t)8ULL);
            if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srcnqtpfma6qe4a, 327, 45);
            uint64_t r15 = (uint64_t)((uint64_t)t13 << (int)n14);
            bool o16 = (uint64_t)(r15 >> (int)n14) != t13;
            if (o16) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 45);
            uint64_t t17 = r15;
            uint64_t t18 = (uint64_t)(t9 | t17);
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t20, gm_srcnqtpfma6qe4a, 327, 68);
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t22 = (uint64_t)t21;
            unsigned __int128 n23 = (unsigned __int128)((uint64_t)16ULL);
            if (n23 >= 64) gm_trap_shift((uint64_t)n23, "u64", gm_srcnqtpfma6qe4a, 327, 64);
            uint64_t r24 = (uint64_t)((uint64_t)t22 << (int)n23);
            bool o25 = (uint64_t)(r24 >> (int)n23) != t22;
            if (o25) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 64);
            uint64_t t26 = r24;
            uint64_t t27 = (uint64_t)(t18 | t26);
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t29, gm_srcnqtpfma6qe4a, 327, 88);
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t31 = (uint64_t)t30;
            unsigned __int128 n32 = (unsigned __int128)((uint64_t)24ULL);
            if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_srcnqtpfma6qe4a, 327, 84);
            uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
            bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
            if (o34) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 84);
            uint64_t t35 = r33;
            uint64_t t36 = (uint64_t)(t27 | t35);
            void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t38, gm_srcnqtpfma6qe4a, 327, 108);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t40 = (uint64_t)t39;
            unsigned __int128 n41 = (unsigned __int128)((uint64_t)32ULL);
            if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcnqtpfma6qe4a, 327, 104);
            uint64_t r42 = (uint64_t)((uint64_t)t40 << (int)n41);
            bool o43 = (uint64_t)(r42 >> (int)n41) != t40;
            if (o43) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 104);
            uint64_t t44 = r42;
            uint64_t t45 = (uint64_t)(t36 | t44);
            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t47, gm_srcnqtpfma6qe4a, 327, 128);
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t46) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t49 = (uint64_t)t48;
            unsigned __int128 n50 = (unsigned __int128)((uint64_t)40ULL);
            if (n50 >= 64) gm_trap_shift((uint64_t)n50, "u64", gm_srcnqtpfma6qe4a, 327, 124);
            uint64_t r51 = (uint64_t)((uint64_t)t49 << (int)n50);
            bool o52 = (uint64_t)(r51 >> (int)n50) != t49;
            if (o52) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 124);
            uint64_t t53 = r51;
            uint64_t t54 = (uint64_t)(t45 | t53);
            void * t55 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t56, gm_srcnqtpfma6qe4a, 327, 148);
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t55) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t58 = (uint64_t)t57;
            unsigned __int128 n59 = (unsigned __int128)((uint64_t)48ULL);
            if (n59 >= 64) gm_trap_shift((uint64_t)n59, "u64", gm_srcnqtpfma6qe4a, 327, 144);
            uint64_t r60 = (uint64_t)((uint64_t)t58 << (int)n59);
            bool o61 = (uint64_t)(r60 >> (int)n59) != t58;
            if (o61) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 144);
            uint64_t t62 = r60;
            uint64_t t63 = (uint64_t)(t54 | t62);
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t65, gm_srcnqtpfma6qe4a, 327, 168);
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t67 = (uint64_t)t66;
            unsigned __int128 n68 = (unsigned __int128)((uint64_t)56ULL);
            if (n68 >= 64) gm_trap_shift((uint64_t)n68, "u64", gm_srcnqtpfma6qe4a, 327, 164);
            uint64_t r69 = (uint64_t)((uint64_t)t67 << (int)n68);
            bool o70 = (uint64_t)(r69 >> (int)n68) != t67;
            if (o70) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 164);
            uint64_t t71 = r69;
            uint64_t t72 = (uint64_t)(t63 | t71);
            F.ret = t72;
            goto gm_fret;
        }
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t74 = ((t73 == ((uint64_t)4ULL)));
        if (t74) {
            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t76, gm_srcnqtpfma6qe4a, 328, 36);
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t78 = (uint64_t)t77;
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t80, gm_srcnqtpfma6qe4a, 328, 49);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t82 = (uint64_t)t81;
            unsigned __int128 n83 = (unsigned __int128)((uint64_t)8ULL);
            if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcnqtpfma6qe4a, 328, 45);
            uint64_t r84 = (uint64_t)((uint64_t)t82 << (int)n83);
            bool o85 = (uint64_t)(r84 >> (int)n83) != t82;
            if (o85) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 328, 45);
            uint64_t t86 = r84;
            uint64_t t87 = (uint64_t)(t78 | t86);
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t89, gm_srcnqtpfma6qe4a, 328, 68);
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t88) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t91 = (uint64_t)t90;
            unsigned __int128 n92 = (unsigned __int128)((uint64_t)16ULL);
            if (n92 >= 64) gm_trap_shift((uint64_t)n92, "u64", gm_srcnqtpfma6qe4a, 328, 64);
            uint64_t r93 = (uint64_t)((uint64_t)t91 << (int)n92);
            bool o94 = (uint64_t)(r93 >> (int)n92) != t91;
            if (o94) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 328, 64);
            uint64_t t95 = r93;
            uint64_t t96 = (uint64_t)(t87 | t95);
            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t98, gm_srcnqtpfma6qe4a, 328, 88);
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t97) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t100 = (uint64_t)t99;
            unsigned __int128 n101 = (unsigned __int128)((uint64_t)24ULL);
            if (n101 >= 64) gm_trap_shift((uint64_t)n101, "u64", gm_srcnqtpfma6qe4a, 328, 84);
            uint64_t r102 = (uint64_t)((uint64_t)t100 << (int)n101);
            bool o103 = (uint64_t)(r102 >> (int)n101) != t100;
            if (o103) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 328, 84);
            uint64_t t104 = r102;
            uint64_t t105 = (uint64_t)(t96 | t104);
            F.ret = t105;
            goto gm_fret;
        }
        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t107 = ((t106 == ((uint64_t)1ULL)));
        if (t107) {
            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t109, gm_srcnqtpfma6qe4a, 329, 36);
            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t111 = (uint64_t)t110;
            F.ret = t111;
            goto gm_fret;
        }
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t113 = ((t112 == ((uint64_t)2ULL)));
        if (t113) {
            void * t114 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t115, gm_srcnqtpfma6qe4a, 330, 36);
            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t114) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t117 = (uint64_t)t116;
            void * t118 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t119, gm_srcnqtpfma6qe4a, 330, 49);
            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t118) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t121 = (uint64_t)t120;
            unsigned __int128 n122 = (unsigned __int128)((uint64_t)8ULL);
            if (n122 >= 64) gm_trap_shift((uint64_t)n122, "u64", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t r123 = (uint64_t)((uint64_t)t121 << (int)n122);
            bool o124 = (uint64_t)(r123 >> (int)n122) != t121;
            if (o124) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t t125 = r123;
            uint64_t t126 = (uint64_t)(t117 | t125);
            F.ret = t126;
            goto gm_fret;
        }
    }
    void * t127 = gm_l0;
    gm_b16_8 t128 = gm_l1;
    unsigned __int128 t129 = gm_f_get_uint_bq8c4b7(t127, t128);
    uint64_t t130 = (uint64_t)t129;
    F.ret = t130;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_read_u6r4vns F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)0));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0ui7njc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_0ui7njc_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bslikk9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_bslikk9 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_u824ov8_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_u824ov8_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_release_jn5kqdi(void * a0, gm_csc7lc6jlkqkuq a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_release_jn5kqdi F;
    void * gm_l0; /* m */
    gm_t2lqu8jsj511d gm_l1; /* mk */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t2lqu8jsj511d, a1);
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    GM_ST(uint64_t, ((((uint8_t *)t2) + 288) + 40), t3);
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    GM_ST(uint64_t, ((((uint8_t *)t4) + 288) + 48), t5);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline int64_t gm_f_sext_g6f00aa(uint64_t a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sext_g6f00aa F;
    uint64_t gm_l0; /* v */
    uint32_t gm_l1; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    int64_t gm_l2;
    {
        {
            uint32_t t7 = gm_l1;
            uint8_t t8 = ((t7 == ((uint32_t)8ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            uint64_t t9 = gm_l0;
            uint8_t t10 = (uint8_t)t9;
            int8_t t11;
            memset(&t11, 0, sizeof t11); memcpy(&t11, ((uint8_t *)&t10), sizeof t11 < 1 ? sizeof t11 : 1);
            int64_t t12 = (int64_t)t11;
            gm_l2 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint32_t t13 = gm_l1;
            uint8_t t14 = ((t13 == ((uint32_t)16ULL)));
            if (!t14) {
                goto gm_lb3;
            }
            uint64_t t15 = gm_l0;
            uint16_t t16 = (uint16_t)t15;
            int16_t t17;
            memset(&t17, 0, sizeof t17); memcpy(&t17, ((uint8_t *)&t16), sizeof t17 < 2 ? sizeof t17 : 2);
            int64_t t18 = (int64_t)t17;
            gm_l2 = t18;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint32_t t19 = gm_l1;
            uint8_t t20 = ((t19 == ((uint32_t)32ULL)));
            if (!t20) {
                goto gm_lb4;
            }
            uint64_t t21 = gm_l0;
            uint32_t t22 = (uint32_t)t21;
            int32_t t23;
            memset(&t23, 0, sizeof t23); memcpy(&t23, ((uint8_t *)&t22), sizeof t23 < 4 ? sizeof t23 : 4);
            int64_t t24 = (int64_t)t23;
            gm_l2 = t24;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint64_t t25 = gm_l0;
            int64_t t26;
            memset(&t26, 0, sizeof t26); memcpy(&t26, ((uint8_t *)&t25), sizeof t26 < 8 ? sizeof t26 : 8);
            gm_l2 = t26;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 14, 41);
    }
gm_lb1:;
    int64_t t27 = gm_l2;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_shl_fast_t4v008q(gm_csfd6et11lk21p a0, gm_csfd6et11lk21p a1, uint8_t a2, uint64_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shl_fast_t4v008q F;
    gm_ttovhfee8mf28 gm_l0; /* t */
    gm_ttovhfee8mf28 gm_l1; /* shift */
    uint8_t gm_l2; /* wrap */
    uint64_t gm_l3; /* p */
    uint64_t gm_l4; /* q */
    uint64_t gm_l5; /* mask */
    uint64_t gm_l6; /* low */
    int64_t gm_l7; /* w */
    GM_STACK_CHECK_SHALLOW(&F, 392u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_ttovhfee8mf28, a0);
    gm_l1 = GM_CONV(gm_ttovhfee8mf28, a1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint64_t t6 = gm_l4;
    uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint64_t t8 = (uint64_t)t7;
    uint8_t t9 = (t6 >= t8);
    if (t9) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
        if (t10) {
            uint64_t t11 = gm_l4;
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            int64_t t13 = gm_f_sext_g6f00aa(t11, t12);
            uint8_t t14 = (t13 < ((int64_t)0LL));
            gm_l9 = t14;
        } else {
            gm_l9 = ((uint8_t)0);
        }
        uint8_t t15 = gm_l9;
        gm_l8 = t15;
    }
    uint8_t t16 = gm_l8;
    if (t16) {
        gm_tf5srh4mp4b3i t17;
        memset(&t17, 0, sizeof t17);
        F.ret = t17;
        goto gm_fret;
    }
    uint32_t t18 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint64_t t19 = gm_f_mask64_vvoc1f6(t18);
    gm_l5 = t19;
    uint64_t t20 = gm_l3;
    uint64_t t21 = gm_l4;
    unsigned __int128 n22 = (unsigned __int128)t21;
    if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_src7nelggmsos42, 324, 13);
    uint64_t t23 = (uint64_t)((uint64_t)t20 << (int)n22);
    uint64_t t24 = gm_l5;
    uint64_t t25 = (uint64_t)(t23 & t24);
    gm_l6 = t25;
    uint8_t t26 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    uint8_t t27 = (uint8_t)!t26;
    if (t27) {
        {
            {
                uint8_t t28 = gm_l2;
                uint8_t t29 = (uint8_t)!t28;
                if (!t29) {
                    goto gm_lb2;
                }
                uint64_t t30 = gm_l6;
                uint64_t t31 = gm_l4;
                unsigned __int128 n32 = (unsigned __int128)t31;
                if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_src7nelggmsos42, 326, 26);
                uint64_t t33 = (uint64_t)(t30 >> (int)n32);
                uint64_t t34 = gm_l3;
                uint8_t t35 = (!(t33 == t34));
                if (!t35) {
                    goto gm_lb2;
                }
                gm_tf5srh4mp4b3i t36;
                memset(&t36, 0, sizeof t36);
                F.ret = t36;
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        uint64_t t37 = gm_l6;
        gm_tf5srh4mp4b3i t38;
        GM_ST(uint8_t, (uint8_t *)&t38 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t38 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t38 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t38), t37);
        ((uint8_t *)&t38)[8] = 1;
        F.ret = t38;
        goto gm_fret;
    }
    uint64_t t39 = gm_l6;
    uint32_t t40 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    int64_t t41 = gm_f_sext_g6f00aa(t39, t40);
    gm_l7 = t41;
    {
        {
            uint8_t t42 = gm_l2;
            uint8_t t43 = (uint8_t)!t42;
            if (!t43) {
                goto gm_lb4;
            }
            int64_t t44 = gm_l7;
            uint64_t t45 = gm_l4;
            uint32_t t46 = (uint32_t)t45;
            unsigned __int128 n47 = (unsigned __int128)t46;
            if (n47 >= 64) gm_trap_shift((uint64_t)n47, "i64", gm_src7nelggmsos42, 330, 22);
            int64_t t48 = (int64_t)(t44 >> (int)n47);
            uint64_t t49 = gm_l3;
            uint32_t t50 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
            int64_t t51 = gm_f_sext_g6f00aa(t49, t50);
            uint8_t t52 = (!(t48 == t51));
            if (!t52) {
                goto gm_lb4;
            }
            gm_tf5srh4mp4b3i t53;
            memset(&t53, 0, sizeof t53);
            F.ret = t53;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    uint64_t t54 = gm_l6;
    gm_tf5srh4mp4b3i t55;
    GM_ST(uint8_t, (uint8_t *)&t55 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t55 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t55 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t55), t54);
    ((uint8_t *)&t55)[8] = 1;
    F.ret = t55;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_shr_fast_a85963d(gm_csfd6et11lk21p a0, gm_csfd6et11lk21p a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shr_fast_a85963d F;
    gm_ttovhfee8mf28 gm_l0; /* t */
    gm_ttovhfee8mf28 gm_l1; /* shift */
    uint64_t gm_l2; /* p */
    uint64_t gm_l3; /* q */
    GM_STACK_CHECK_SHALLOW(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_ttovhfee8mf28, a0);
    gm_l1 = GM_CONV(gm_ttovhfee8mf28, a1);
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    uint64_t t2 = gm_l3;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint64_t t4 = (uint64_t)t3;
    uint8_t t5 = (t2 >= t4);
    if (t5) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)&gm_l1));
        if (t6) {
            uint64_t t7 = gm_l3;
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            int64_t t9 = gm_f_sext_g6f00aa(t7, t8);
            uint8_t t10 = (t9 < ((int64_t)0LL));
            gm_l5 = t10;
        } else {
            gm_l5 = ((uint8_t)0);
        }
        uint8_t t11 = gm_l5;
        gm_l4 = t11;
    }
    uint8_t t12 = gm_l4;
    if (t12) {
        gm_tf5srh4mp4b3i t13;
        memset(&t13, 0, sizeof t13);
        F.ret = t13;
        goto gm_fret;
    }
    uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&gm_l0));
    if (t14) {
        uint64_t t15 = gm_l2;
        uint32_t t16 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        int64_t t17 = gm_f_sext_g6f00aa(t15, t16);
        uint64_t t18 = gm_l3;
        uint32_t t19 = (uint32_t)t18;
        unsigned __int128 n20 = (unsigned __int128)t19;
        if (n20 >= 64) gm_trap_shift((uint64_t)n20, "i64", gm_src7nelggmsos42, 315, 21);
        int64_t t21 = (int64_t)(t17 >> (int)n20);
        uint64_t t22;
        memset(&t22, 0, sizeof t22); memcpy(&t22, ((uint8_t *)&t21), sizeof t22 < 8 ? sizeof t22 : 8);
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
        uint64_t t24 = gm_f_mask64_vvoc1f6(t23);
        uint64_t t25 = (uint64_t)(t22 & t24);
        gm_tf5srh4mp4b3i t26;
        GM_ST(uint8_t, (uint8_t *)&t26 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t26), t25);
        ((uint8_t *)&t26)[8] = 1;
        gm_l6 = t26;
    } else {
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        uint32_t t29 = (uint32_t)t28;
        unsigned __int128 n30 = (unsigned __int128)t29;
        if (n30 >= 64) gm_trap_shift((uint64_t)n30, "u64", gm_src7nelggmsos42, 315, 85);
        uint64_t t31 = (uint64_t)(t27 >> (int)n30);
        gm_tf5srh4mp4b3i t32;
        GM_ST(uint8_t, (uint8_t *)&t32 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t32 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t32 + 12, 0);
        GM_ST(uint64_t, ((uint8_t *)&t32), t31);
        ((uint8_t *)&t32)[8] = 1;
        gm_l6 = t32;
    }
    gm_tf5srh4mp4b3i t33 = gm_l6;
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slot_d_q5v1jqa(void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_slot_d_q5v1jqa F;
    void * gm_l0; /* regs */
    uint32_t gm_l1; /* at */
    uint32_t gm_l2; /* d */
    uint32_t gm_l3; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    uint64_t t4 = (uint64_t)t3;
    void * t5 = gm_l0;
    uint32_t t6 = gm_l2;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t5) + (uintptr_t)t6 * 8));
    uint64_t t8 = gm_f_us_cuv01fp(t7);
    uint64_t r9; bool o10 = __builtin_add_overflow(t4, t8, &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srckqas99ada0fa, 406, 77);
    uint64_t t11 = r9;
    void * t12 = gm_f_fat_pnqciib(t2, t11);
    uint32_t t13 = gm_l3;
    uint64_t t14 = ((uintptr_t)t13) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t12 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_st_rd_pllmvg8(void * a0, void * a1, uint64_t a2, uint32_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st_rd_pllmvg8 F;
    void * gm_l0; /* m */
    void * gm_l1; /* regs */
    uint64_t gm_l2; /* o */
    uint32_t gm_l3; /* size */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint64_t t4 = gm_l2;
    void * t5 = gm_f_fat_pnqciib(t3, t4);
    uint32_t t6 = gm_l3;
    uint64_t t7 = ((uintptr_t)t6) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    uint64_t t10 = gm_f_rd_word_8flcq6o(t2, t9);
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_st_wr_lfidc38(void * a0, void * a1, uint64_t a2, uint32_t a3, uint64_t a4) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_st_wr_lfidc38 F;
    void * gm_l0; /* m */
    void * gm_l1; /* regs */
    uint64_t gm_l2; /* o */
    uint32_t gm_l3; /* size */
    uint64_t gm_l4; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint64_t t4 = gm_l2;
    void * t5 = gm_f_fat_pnqciib(t3, t4);
    uint32_t t6 = gm_l3;
    uint64_t t7 = ((uintptr_t)t6) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(t7));
    uint64_t t9 = gm_l4;
    gm_f_wr_word_npte9fs(t2, t8, t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_stack_position_cf6599d(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_stack_position_cf6599d F;
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_x_gm_stack_position_vhi1ku1();
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_tmp_8k6u9c9 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    void * gm_l2; /* sc */
    gm_b16_8 gm_l3; /* chunk */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* top */
    uint64_t gm_l6; /* size */
    gm_b16_8 gm_l7; /* b */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 288);
    gm_l2 = t3;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    void * t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 40));
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 391, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t x27 = t23;
    uint64_t r25 = (uint64_t)(x27 - t24); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 395, 12);
    uint64_t t28 = r25;
    gm_l5 = t28;
    uint64_t t29 = gm_l1;
    uint64_t t30 = gm_f_us_cuv01fp(t29);
    gm_l6 = t30;
    uint64_t t31 = gm_l1;
    uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
    if (t32) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t33 = gm_l5;
        uint64_t t34 = gm_l6;
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 397, 18);
        uint64_t t37 = r35;
        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t39 = (t37 > t38);
        gm_l8 = t39;
    }
    uint8_t t40 = gm_l8;
    if (t40) {
        void * t41 = gm_l0;
        uint64_t t42 = gm_l1;
        gm_b16_8 t43 = gm_f_tmp_next_dalgo1f((void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t43;
        goto gm_fret;
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t46 = gm_l5;
    uint64_t t47 = gm_l5;
    uint64_t t48 = gm_l6;
    uint64_t r49; bool o50 = __builtin_add_overflow(t47, t48, &r49);
    if (o50) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 21);
    uint64_t t51 = r49;
    uint64_t t52 = (uintptr_t)t46;
    uint64_t t53 = (uintptr_t)t51;
    if (t52 > t53 || t53 > (uintptr_t)t45) gm_trap_slice(t52, t53, t45, gm_srcpit8mdn0781q, 398, 10);
    uint64_t t54 = ((uintptr_t)t51) - (uintptr_t)t46;
    gm_b16_8 t55;
    GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
    gm_l7 = t55;
    void * t56 = gm_l2;
    uint64_t t57 = gm_l5;
    uint64_t t58 = gm_l6;
    uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
    if (o60) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 399, 14);
    uint64_t t61 = r59;
    GM_ST(uint64_t, (((uint8_t *)t56) + 48), t61);
    gm_b16_8 t62 = gm_l7;
    gm_f_fill_abmf5g5(t62, ((uint8_t)0ULL));
    gm_b16_8 t63 = gm_l7;
    F.ret = t63;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_j7f0pmi(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_j7f0pmi F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_us_cuv01fp F;
    uint64_t gm_l0; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_qalkbv1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint8_t gm_l3; /* write */
    uint64_t gm_l4; /* p */
    void * gm_l5; /* pg */
    void * gm_l6; /* ss */
    uint64_t gm_l7; /* rel */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* s */
    uint64_t gm_l10; /* off */
    GM_STACK_CHECK_SHALLOW(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 40));
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t x26 = t21;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t27 = r24;
    gm_l7 = t27;
    uint64_t t28 = gm_l7;
    void * t29 = gm_l5;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
    unsigned __int128 n31 = (unsigned __int128)t30;
    if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t32 = (uint64_t)(t28 >> (int)n31);
    gm_l8 = t32;
    void * t33 = gm_l6;
    uint64_t t34 = gm_l8;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    void * t36 = (void *)(((uint8_t *)t33) + (uintptr_t)t35 * 24);
    gm_l9 = t36;
    uint64_t t37 = gm_l7;
    uint64_t t38 = gm_l8;
    void * t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
    unsigned __int128 n41 = (unsigned __int128)t40;
    if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r42 = (uint64_t)((uint64_t)t38 << (int)n41);
    bool o43 = (uint64_t)(r42 >> (int)n41) != t38;
    if (o43) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t44 = r42;
    uint64_t x47 = t37;
    uint64_t r45 = (uint64_t)(x47 - t44); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r45;
    gm_l10 = t48;
    void * t49 = gm_l9;
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 17));
    uint8_t t51 = (uint8_t)!t50;
    if (t51) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t52 = gm_l2;
        void * t53 = gm_l9;
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
        uint8_t t55 = (t52 > t54);
        gm_l13 = t55;
    }
    uint8_t t56 = gm_l13;
    if (t56) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t57 = gm_l10;
        void * t58 = gm_l9;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 8));
        uint64_t t60 = gm_l2;
        uint64_t x63 = t59;
        uint64_t r61 = (uint64_t)(x63 - t60); bool o62 = r61 > x63;
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t64 = r61;
        uint8_t t65 = (t57 > t64);
        gm_l12 = t65;
    }
    uint8_t t66 = gm_l12;
    if (t66) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t67 = gm_l3;
        if (t67) {
            void * t68 = gm_l9;
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t68) + 18));
            uint8_t t70 = (uint8_t)!t69;
            gm_l14 = t70;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t71 = gm_l14;
        gm_l11 = t71;
    }
    uint8_t t72 = gm_l11;
    if (t72) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t73 = gm_l9;
    void * t74 = GM_LD(void *, ((uint8_t *)t73));
    uint64_t t75 = gm_l10;
    uint64_t t76 = gm_f_us_cuv01fp(t75);
    void * t77 = (void *)(((uint8_t *)t74) + (uintptr_t)t76 * 1);
    void * t78 = t77;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_vm_cx_leave_jf4mqal(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2) {
    struct gm_fr_vm_cx_leave_jf4mqal F;
    void * gm_l0; /* m */
    void * gm_l1; /* act */
    uint32_t gm_l2; /* cx */
    GM_STACK_CHECK(&F, 73u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l1;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 8));
    uint32_t t4 = gm_l2;
    uint8_t t5 = ((t3 == t4));
    if (t5) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l1;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 8));
    uint32_t t9 = gm_l2;
    gm_b0_1 t10 = gm_f_pop_ctx_jivp36j((void *)NULL, cx, NULL, t6, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t11 = gm_l1;
    uint32_t t12 = gm_l2;
    GM_ST(uint32_t, (((uint8_t *)t11) + 8), t12);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_vm_cx_restore_2jns8vt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3) {
    struct gm_fr_vm_cx_restore_2jns8vt F;
    void * gm_l0; /* m */
    void * gm_l1; /* act */
    void * gm_l2; /* regs */
    uint32_t gm_l3; /* r */
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    void * t4 = gm_l2;
    uint32_t t5 = gm_l3;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + (uintptr_t)t5 * 8));
    if (!((uint64_t)(t6) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nelggmsos42, 393, 101);
    uint32_t t7 = (uint32_t)t6;
    gm_b0_1 t8 = gm_f_vm_cx_leave_jf4mqal((void *)NULL, cx, NULL, t2, t3, t7);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_vm_dest_oijke4d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1, uint8_t a2, void * a3, void * a4, gm_b16_8 a5, gm_b16_8 a6) {
    struct gm_fr_vm_dest_oijke4d F;
    void * gm_l0; /* m */
    gm_tj2m9dbh1ekv6 gm_l1; /* dst */
    uint8_t gm_l2; /* direct */
    void * gm_l3; /* n */
    void * gm_l4; /* regs */
    gm_b16_8 gm_l5; /* ret */
    gm_b16_8 gm_l6; /* b */
    uint32_t gm_l7; /* r */
    uint32_t gm_l8; /* at */
    GM_STACK_CHECK(&F, 611u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_b16_8 gm_l9;
    gm_b16_8 gm_l10;
    gm_b16_8 gm_l11;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)1ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l7 = t9;
            uint8_t t10 = gm_l2;
            if (t10) {
                void * t11 = gm_l4;
                uint32_t t12 = gm_l7;
                uint64_t t13 = (uint64_t)t12;
                uint64_t r14; bool o15 = __builtin_mul_overflow(t13, ((uint64_t)8ULL), &r14);
                if (o15) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 510, 38);
                uint64_t t16 = r14;
                void * t17 = gm_f_fat_pnqciib(t11, t16);
                void * t18 = gm_l3;
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t18) + 64));
                uint64_t t20 = gm_f_us_cuv01fp(t19);
                uint64_t t21 = ((uintptr_t)t20) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t22;
                GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
                gm_l10 = t22;
            } else {
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                void * t25 = gm_l3;
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 64));
                uint64_t t27 = gm_f_us_cuv01fp(t26);
                uint64_t t28 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t29 = (uintptr_t)t27;
                if (t28 > t29 || t29 > (uintptr_t)t24) gm_trap_slice(t28, t29, t24, gm_src7nelggmsos42, 510, 76);
                uint64_t t30 = ((uintptr_t)t27) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t31;
                GM_ST(void *, (uint8_t *)&t31, (void *)(((uint8_t *)t23 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(t30));
                gm_l10 = t31;
            }
            gm_b16_8 t32 = gm_l10;
            gm_l9 = t32;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
            if (!t34) {
                goto gm_lb3;
            }
            void * t35 = gm_l3;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)t35) + 64));
            uint8_t t37 = (t36 <= ((uint64_t)8ULL));
            if (t37) {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                void * t40 = gm_l3;
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t40) + 64));
                uint64_t t42 = gm_f_us_cuv01fp(t41);
                uint64_t t43 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t44 = (uintptr_t)t42;
                if (t43 > t44 || t44 > (uintptr_t)t39) gm_trap_slice(t43, t44, t39, gm_src7nelggmsos42, 511, 31);
                uint64_t t45 = ((uintptr_t)t42) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t46;
                GM_ST(void *, (uint8_t *)&t46, (void *)(((uint8_t *)t38 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(t45));
                gm_l11 = t46;
            } else {
                void * t47 = gm_l0;
                void * t48 = gm_l3;
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 64));
                gm_b16_8 t50 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t47, t49);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l11 = t50;
            }
            gm_b16_8 t51 = gm_l11;
            gm_l9 = t51;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)2ULL));
            if (!t53) {
                goto gm_lb4;
            }
            uint32_t t54 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l8 = t54;
            void * t55 = gm_l4;
            uint32_t t56 = gm_l8;
            uint64_t t57 = (uint64_t)t56;
            void * t58 = gm_f_fat_pnqciib(t55, t57);
            void * t59 = gm_l3;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 64));
            uint64_t t61 = gm_f_us_cuv01fp(t60);
            uint64_t t62 = ((uintptr_t)t61) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t63;
            GM_ST(void *, (uint8_t *)&t63, (void *)(((uint8_t *)t58 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(t62));
            gm_l9 = t63;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)3ULL));
            if (!t65) {
                goto gm_lb5;
            }
            gm_b16_8 t66 = gm_l5;
            gm_l9 = t66;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 509, 120);
    }
gm_lb1:;
    gm_b16_8 t67 = gm_l9;
    F.ret = t67;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_vm_direct_ohkr6nl(void * a0, void * a1, gm_tj2m9dbh1ekv6 a2, void * a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_direct_ohkr6nl F;
    void * gm_l0; /* m */
    void * gm_l1; /* caller */
    gm_tj2m9dbh1ekv6 gm_l2; /* dst */
    void * gm_l3; /* regs */
    uint32_t gm_l4; /* r */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        {
            uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)1ULL));
            if (!t5) {
                goto gm_lb2;
            }
            uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            gm_l4 = t6;
            void * t7 = gm_l0;
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 18));
            if (!t8) {
                goto gm_lb2;
            }
            uint32_t t9 = gm_l4;
            uint64_t t10 = (uint64_t)t9;
            uint64_t r11; bool o12 = __builtin_mul_overflow(t10, ((uint64_t)8ULL), &r11);
            if (o12) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 499, 44);
            uint64_t t13 = r11;
            void * t14 = gm_l1;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t14) + 40));
            uint8_t t16 = (t13 >= t15);
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = gm_l3;
            uint32_t t18 = gm_l4;
            GM_ST(uint64_t, (((uint8_t *)t17) + (uintptr_t)t18 * 8), ((uint64_t)0ULL));
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_vm_put_args_80mc3gd(void * a0, void * a1, uint64_t a2, gm_b16_8 a3, void * a4, gm_b16_8 a5) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_vm_put_args_80mc3gd F;
    void * gm_l0; /* m */
    void * gm_l1; /* info */
    uint64_t gm_l2; /* first */
    gm_b16_8 gm_l3; /* args */
    void * gm_l4; /* regs */
    gm_b16_8 gm_l5; /* store */
    uint64_t gm_l6; /* i */
    uint64_t gm_l7; /* p */
    uint64_t gm_l8; /* off */
    uint32_t gm_l9; /* r */
    uint32_t gm_l10; /* at */
    uint32_t gm_l11; /* size */
    uint64_t gm_l12; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 757u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l6;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = gm_l1;
                void * t14 = GM_LD(void *, ((uint8_t *)t13));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)t13) + 8));
                uint64_t t16 = gm_l2;
                uint64_t t17 = gm_l6;
                uint64_t r18; bool o19 = __builtin_add_overflow(t16, t17, &r18);
                if (o19) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 474, 32);
                uint64_t t20 = r18;
                if ((uintptr_t)t20 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t20, t15, gm_src7nelggmsos42, 474, 20);
                uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t14) + (uintptr_t)t20 * 4));
                uint64_t t22 = (uint64_t)t21;
                gm_l7 = t22;
                void * t23 = gm_l1;
                void * t24 = GM_LD(void *, (((uint8_t *)t23) + 64));
                uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 64) + 8));
                uint64_t t26 = gm_l7;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_src7nelggmsos42, 475, 19);
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)t24) + (uintptr_t)t26 * 8));
                uint64_t t28 = gm_f_us_cuv01fp(t27);
                gm_l8 = t28;
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t31 = gm_l6;
                {
                    {
                        uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t29) + (uintptr_t)t31 * 12) + 0));
                        uint8_t t33 = (uint8_t)(t32 == ((uint8_t)0ULL));
                        if (!t33) {
                            goto gm_lb5;
                        }
                        uint32_t t34 = GM_LD(uint32_t, ((((uint8_t *)t29) + (uintptr_t)t31 * 12) + 4));
                        gm_l9 = t34;
                        {
                            {
                                void * t35 = gm_l0;
                                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t35) + 18));
                                if (!t36) {
                                    goto gm_lb7;
                                }
                                void * t37 = gm_l1;
                                void * t38 = GM_LD(void *, (((uint8_t *)t37) + 112));
                                uint64_t t39 = GM_LD(uint64_t, ((((uint8_t *)t37) + 112) + 8));
                                uint64_t t40 = gm_l7;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src7nelggmsos42, 479, 42);
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)t40 * 1));
                                uint8_t t42 = (uint8_t)!t41;
                                if (!t42) {
                                    goto gm_lb7;
                                }
                                void * t43 = gm_l1;
                                void * t44 = GM_LD(void *, (((uint8_t *)t43) + 80));
                                uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 80) + 8));
                                uint64_t t46 = gm_l7;
                                if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_src7nelggmsos42, 479, 64);
                                uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t44) + (uintptr_t)t46 * 8));
                                uint8_t t48 = (t47 > ((uint64_t)0ULL));
                                if (!t48) {
                                    goto gm_lb7;
                                }
                                void * t49 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                if ((uintptr_t)t49 % 8 != 0) gm_trap_misaligned((uintptr_t)t49, 8, gm_src7nelggmsos42, 480, 21);
                                void * t50 = t49;
                                uint64_t t51 = gm_l8;
                                if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_src7nelggmsos42, 480, 44);
                                uint64_t t52 = (uint64_t)(t51 / ((uint64_t)8ULL));
                                void * t53 = gm_l4;
                                uint32_t t54 = gm_l9;
                                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)t53) + (uintptr_t)t54 * 8));
                                GM_ST(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8), t55);
                                goto gm_lb6;
                            }
gm_lb7:;
                            void * t56 = gm_l0;
                            void * t57 = GM_LD(void *, ((uint8_t *)&gm_l5));
                            uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint64_t t59 = gm_l8;
                            uint64_t t60 = gm_l8;
                            void * t61 = gm_l1;
                            void * t62 = GM_LD(void *, (((uint8_t *)t61) + 80));
                            uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 80) + 8));
                            uint64_t t64 = gm_l7;
                            if ((uintptr_t)t64 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t64, t63, gm_src7nelggmsos42, 482, 51);
                            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t62) + (uintptr_t)t64 * 8));
                            uint64_t t66 = gm_f_us_cuv01fp(t65);
                            uint64_t r67; bool o68 = __builtin_add_overflow(t60, t66, &r67);
                            if (o68) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 482, 42);
                            uint64_t t69 = r67;
                            uint64_t t70 = (uintptr_t)t59;
                            uint64_t t71 = (uintptr_t)t69;
                            if (t70 > t71 || t71 > (uintptr_t)t58) gm_trap_slice(t70, t71, t58, gm_src7nelggmsos42, 482, 31);
                            uint64_t t72 = ((uintptr_t)t69) - (uintptr_t)t59;
                            gm_b16_8 t73;
                            GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t57 + (uintptr_t)t59 * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
                            void * t74 = gm_l4;
                            uint32_t t75 = gm_l9;
                            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t74) + (uintptr_t)t75 * 8));
                            gm_f_wr_word_npte9fs(t56, t73, t76);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t29) + (uintptr_t)t31 * 12) + 0));
                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)1ULL));
                        if (!t78) {
                            goto gm_lb8;
                        }
                        uint32_t t79 = GM_LD(uint32_t, ((((uint8_t *)t29) + (uintptr_t)t31 * 12) + 4));
                        gm_l10 = t79;
                        uint32_t t80 = GM_LD(uint32_t, (((((uint8_t *)t29) + (uintptr_t)t31 * 12) + 4) + 4));
                        gm_l11 = t80;
                        uint32_t t81 = gm_l11;
                        uint64_t t82 = (uint64_t)t81;
                        gm_l12 = t82;
                        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t85 = gm_l8;
                        uint64_t t86 = gm_l8;
                        uint64_t t87 = gm_l12;
                        uint64_t r88; bool o89 = __builtin_add_overflow(t86, t87, &r88);
                        if (o89) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 487, 28);
                        uint64_t t90 = r88;
                        uint64_t t91 = (uintptr_t)t85;
                        uint64_t t92 = (uintptr_t)t90;
                        if (t91 > t92 || t92 > (uintptr_t)t84) gm_trap_slice(t91, t92, t84, gm_src7nelggmsos42, 487, 17);
                        uint64_t t93 = ((uintptr_t)t90) - (uintptr_t)t85;
                        gm_b16_8 t94;
                        GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t83 + (uintptr_t)t85 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                        void * t95 = gm_l4;
                        uint32_t t96 = gm_l10;
                        uint64_t t97 = (uint64_t)t96;
                        void * t98 = gm_f_fat_pnqciib(t95, t97);
                        uint64_t t99 = gm_l12;
                        uint64_t t100 = ((uintptr_t)t99) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t101;
                        GM_ST(void *, (uint8_t *)&t101, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(t100));
                        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                        gm_f_copy_from_f7j6p05(t94, t102);
                        goto gm_lb4;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 476, 9);
                }
gm_lb4:;
                uint64_t t103 = gm_l6;
                uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                if (o105) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 490, 9);
                uint64_t t106 = r104;
                gm_l6 = t106;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_vm_sub_uskpr78(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, void * a2) {
    struct gm_fr_vm_sub_uskpr78 F;
    void * gm_l0; /* m */
    gm_tbl8il92l97ut gm_l1; /* a */
    void * gm_l2; /* code */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_tbl8il92l97ut t3 = gm_l1;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)t5) + 24));
    gm_f_vm_run_j1mlbuk((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4, t6);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_word_eq_8jc0uot(gm_tmn7n0n9raou5 a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_word_eq_8jc0uot F;
    gm_tmn7n0n9raou5 gm_l0; /* how */
    uint64_t gm_l1; /* p */
    uint64_t gm_l2; /* q */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l3;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)3ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint64_t t9 = gm_l1;
            double t10;
            memset(&t10, 0, sizeof t10); memcpy(&t10, ((uint8_t *)&t9), sizeof t10 < 8 ? sizeof t10 : 8);
            uint64_t t11 = gm_l2;
            double t12;
            memset(&t12, 0, sizeof t12); memcpy(&t12, ((uint8_t *)&t11), sizeof t12 < 8 ? sizeof t12 : 8);
            uint8_t t13 = ((t10 == t12));
            gm_l3 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)2ULL));
            if (!t15) {
                goto gm_lb3;
            }
            uint64_t t16 = gm_l1;
            uint32_t t17 = (uint32_t)t16;
            float t18;
            memset(&t18, 0, sizeof t18); memcpy(&t18, ((uint8_t *)&t17), sizeof t18 < 4 ? sizeof t18 : 4);
            uint64_t t19 = gm_l2;
            uint32_t t20 = (uint32_t)t19;
            float t21;
            memset(&t21, 0, sizeof t21); memcpy(&t21, ((uint8_t *)&t20), sizeof t21 < 4 ? sizeof t21 : 4);
            uint8_t t22 = ((t18 == t21));
            gm_l3 = t22;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)4ULL));
            if (!t24) {
                goto gm_lb4;
            }
            uint64_t t25 = gm_l1;
            uint8_t t26 = (!(t25 == ((uint64_t)0ULL)));
            uint64_t t27 = gm_l2;
            uint8_t t28 = (!(t27 == ((uint64_t)0ULL)));
            uint8_t t29 = ((t26 == t28));
            gm_l3 = t29;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint64_t t30 = gm_l1;
            uint64_t t31 = gm_l2;
            uint8_t t32 = ((t30 == t31));
            gm_l3 = t32;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 71, 51);
    }
gm_lb1:;
    uint8_t t33 = gm_l3;
    F.ret = t33;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_word_less_l13biee(gm_ts6oqppjh0ba3 a0, gm_tmn7n0n9raou5 a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_word_less_l13biee F;
    gm_ts6oqppjh0ba3 gm_l0; /* op */
    gm_tmn7n0n9raou5 gm_l1; /* how */
    uint64_t gm_l2; /* p */
    uint64_t gm_l3; /* q */
    uint32_t gm_l4; /* bits */
    int64_t gm_l5; /* x */
    int64_t gm_l6; /* y */
    double gm_l7; /* x */
    double gm_l8; /* y */
    float gm_l9; /* x */
    float gm_l10; /* y */
    GM_STACK_CHECK_SHALLOW(&F, 460u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)1ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
            gm_l4 = t29;
            uint64_t t30 = gm_l2;
            uint32_t t31 = gm_l4;
            int64_t t32 = gm_f_sext_g6f00aa(t30, t31);
            gm_l5 = t32;
            uint64_t t33 = gm_l3;
            uint32_t t34 = gm_l4;
            int64_t t35 = gm_f_sext_g6f00aa(t33, t34);
            gm_l6 = t35;
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)10ULL));
                    if (!t37) {
                        goto gm_lb4;
                    }
                    int64_t t38 = gm_l5;
                    int64_t t39 = gm_l6;
                    uint8_t t40 = (t38 < t39);
                    gm_l12 = t40;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t42 = (uint8_t)(t41 == ((uint8_t)11ULL));
                    if (!t42) {
                        goto gm_lb5;
                    }
                    int64_t t43 = gm_l5;
                    int64_t t44 = gm_l6;
                    uint8_t t45 = (t43 <= t44);
                    gm_l12 = t45;
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)12ULL));
                    if (!t47) {
                        goto gm_lb6;
                    }
                    int64_t t48 = gm_l5;
                    int64_t t49 = gm_l6;
                    uint8_t t50 = (t48 > t49);
                    gm_l12 = t50;
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    int64_t t51 = gm_l5;
                    int64_t t52 = gm_l6;
                    uint8_t t53 = (t51 >= t52);
                    gm_l12 = t53;
                    goto gm_lb3;
                }
gm_lb7:;
                gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 34, 9);
            }
gm_lb3:;
            uint8_t t54 = gm_l12;
            gm_l11 = t54;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)3ULL));
            if (!t56) {
                goto gm_lb8;
            }
            uint64_t t57 = gm_l2;
            double t58;
            memset(&t58, 0, sizeof t58); memcpy(&t58, ((uint8_t *)&t57), sizeof t58 < 8 ? sizeof t58 : 8);
            gm_l7 = t58;
            uint64_t t59 = gm_l3;
            double t60;
            memset(&t60, 0, sizeof t60); memcpy(&t60, ((uint8_t *)&t59), sizeof t60 < 8 ? sizeof t60 : 8);
            gm_l8 = t60;
            {
                {
                    uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t62 = (uint8_t)(t61 == ((uint8_t)10ULL));
                    if (!t62) {
                        goto gm_lb10;
                    }
                    double t63 = gm_l7;
                    double t64 = gm_l8;
                    uint8_t t65 = (t63 < t64);
                    gm_l13 = t65;
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)11ULL));
                    if (!t67) {
                        goto gm_lb11;
                    }
                    double t68 = gm_l7;
                    double t69 = gm_l8;
                    uint8_t t70 = (t68 <= t69);
                    gm_l13 = t70;
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)12ULL));
                    if (!t72) {
                        goto gm_lb12;
                    }
                    double t73 = gm_l7;
                    double t74 = gm_l8;
                    uint8_t t75 = (t73 > t74);
                    gm_l13 = t75;
                    goto gm_lb9;
                }
gm_lb12:;
                {
                    double t76 = gm_l7;
                    double t77 = gm_l8;
                    uint8_t t78 = (t76 >= t77);
                    gm_l13 = t78;
                    goto gm_lb9;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 44, 9);
            }
gm_lb9:;
            uint8_t t79 = gm_l13;
            gm_l11 = t79;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)2ULL));
            if (!t81) {
                goto gm_lb14;
            }
            uint64_t t82 = gm_l2;
            uint32_t t83 = (uint32_t)t82;
            float t84;
            memset(&t84, 0, sizeof t84); memcpy(&t84, ((uint8_t *)&t83), sizeof t84 < 4 ? sizeof t84 : 4);
            gm_l9 = t84;
            uint64_t t85 = gm_l3;
            uint32_t t86 = (uint32_t)t85;
            float t87;
            memset(&t87, 0, sizeof t87); memcpy(&t87, ((uint8_t *)&t86), sizeof t87 < 4 ? sizeof t87 : 4);
            gm_l10 = t87;
            {
                {
                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)10ULL));
                    if (!t89) {
                        goto gm_lb16;
                    }
                    float t90 = gm_l9;
                    float t91 = gm_l10;
                    uint8_t t92 = (t90 < t91);
                    gm_l14 = t92;
                    goto gm_lb15;
                }
gm_lb16:;
                {
                    uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t94 = (uint8_t)(t93 == ((uint8_t)11ULL));
                    if (!t94) {
                        goto gm_lb17;
                    }
                    float t95 = gm_l9;
                    float t96 = gm_l10;
                    uint8_t t97 = (t95 <= t96);
                    gm_l14 = t97;
                    goto gm_lb15;
                }
gm_lb17:;
                {
                    uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t99 = (uint8_t)(t98 == ((uint8_t)12ULL));
                    if (!t99) {
                        goto gm_lb18;
                    }
                    float t100 = gm_l9;
                    float t101 = gm_l10;
                    uint8_t t102 = (t100 > t101);
                    gm_l14 = t102;
                    goto gm_lb15;
                }
gm_lb18:;
                {
                    float t103 = gm_l9;
                    float t104 = gm_l10;
                    uint8_t t105 = (t103 >= t104);
                    gm_l14 = t105;
                    goto gm_lb15;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 54, 9);
            }
gm_lb15:;
            uint8_t t106 = gm_l14;
            gm_l11 = t106;
            goto gm_lb1;
        }
gm_lb14:;
        {
            {
                {
                    uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t108 = (uint8_t)(t107 == ((uint8_t)10ULL));
                    if (!t108) {
                        goto gm_lb22;
                    }
                    uint64_t t109 = gm_l2;
                    uint64_t t110 = gm_l3;
                    uint8_t t111 = (t109 < t110);
                    gm_l15 = t111;
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)11ULL));
                    if (!t113) {
                        goto gm_lb23;
                    }
                    uint64_t t114 = gm_l2;
                    uint64_t t115 = gm_l3;
                    uint8_t t116 = (t114 <= t115);
                    gm_l15 = t116;
                    goto gm_lb21;
                }
gm_lb23:;
                {
                    uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
                    uint8_t t118 = (uint8_t)(t117 == ((uint8_t)12ULL));
                    if (!t118) {
                        goto gm_lb24;
                    }
                    uint64_t t119 = gm_l2;
                    uint64_t t120 = gm_l3;
                    uint8_t t121 = (t119 > t120);
                    gm_l15 = t121;
                    goto gm_lb21;
                }
gm_lb24:;
                {
                    uint64_t t122 = gm_l2;
                    uint64_t t123 = gm_l3;
                    uint8_t t124 = (t122 >= t123);
                    gm_l15 = t124;
                    goto gm_lb21;
                }
gm_lb25:;
                gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 61, 10);
            }
gm_lb21:;
            uint8_t t125 = gm_l15;
            gm_l11 = t125;
            goto gm_lb1;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_srch12rfrebvus5, 30, 68);
    }
gm_lb1:;
    uint8_t t126 = gm_l11;
    F.ret = t126;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wr_word_npte9fs F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 17));
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)8ULL)));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t7, gm_srcnqtpfma6qe4a, 340, 13);
            uint64_t t8 = gm_l2;
            uint8_t t9 = (uint8_t)t8;
            GM_ST(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1), t9);
            void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t11, gm_srcnqtpfma6qe4a, 341, 13);
            uint64_t t12 = gm_l2;
            unsigned __int128 n13 = (unsigned __int128)((uint64_t)8ULL);
            if (n13 >= 64) gm_trap_shift((uint64_t)n13, "u64", gm_srcnqtpfma6qe4a, 341, 21);
            uint64_t t14 = (uint64_t)(t12 >> (int)n13);
            uint8_t t15 = (uint8_t)t14;
            GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)1ULL) * 1), t15);
            void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t17, gm_srcnqtpfma6qe4a, 342, 13);
            uint64_t t18 = gm_l2;
            unsigned __int128 n19 = (unsigned __int128)((uint64_t)16ULL);
            if (n19 >= 64) gm_trap_shift((uint64_t)n19, "u64", gm_srcnqtpfma6qe4a, 342, 21);
            uint64_t t20 = (uint64_t)(t18 >> (int)n19);
            uint8_t t21 = (uint8_t)t20;
            GM_ST(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)2ULL) * 1), t21);
            void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t23, gm_srcnqtpfma6qe4a, 343, 13);
            uint64_t t24 = gm_l2;
            unsigned __int128 n25 = (unsigned __int128)((uint64_t)24ULL);
            if (n25 >= 64) gm_trap_shift((uint64_t)n25, "u64", gm_srcnqtpfma6qe4a, 343, 21);
            uint64_t t26 = (uint64_t)(t24 >> (int)n25);
            uint8_t t27 = (uint8_t)t26;
            GM_ST(uint8_t, (((uint8_t *)t22) + (uintptr_t)((uint64_t)3ULL) * 1), t27);
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t29, gm_srcnqtpfma6qe4a, 344, 13);
            uint64_t t30 = gm_l2;
            unsigned __int128 n31 = (unsigned __int128)((uint64_t)32ULL);
            if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcnqtpfma6qe4a, 344, 21);
            uint64_t t32 = (uint64_t)(t30 >> (int)n31);
            uint8_t t33 = (uint8_t)t32;
            GM_ST(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)4ULL) * 1), t33);
            void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t35, gm_srcnqtpfma6qe4a, 345, 13);
            uint64_t t36 = gm_l2;
            unsigned __int128 n37 = (unsigned __int128)((uint64_t)40ULL);
            if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_srcnqtpfma6qe4a, 345, 21);
            uint64_t t38 = (uint64_t)(t36 >> (int)n37);
            uint8_t t39 = (uint8_t)t38;
            GM_ST(uint8_t, (((uint8_t *)t34) + (uintptr_t)((uint64_t)5ULL) * 1), t39);
            void * t40 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t41, gm_srcnqtpfma6qe4a, 346, 13);
            uint64_t t42 = gm_l2;
            unsigned __int128 n43 = (unsigned __int128)((uint64_t)48ULL);
            if (n43 >= 64) gm_trap_shift((uint64_t)n43, "u64", gm_srcnqtpfma6qe4a, 346, 21);
            uint64_t t44 = (uint64_t)(t42 >> (int)n43);
            uint8_t t45 = (uint8_t)t44;
            GM_ST(uint8_t, (((uint8_t *)t40) + (uintptr_t)((uint64_t)6ULL) * 1), t45);
            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t47, gm_srcnqtpfma6qe4a, 347, 13);
            uint64_t t48 = gm_l2;
            unsigned __int128 n49 = (unsigned __int128)((uint64_t)56ULL);
            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srcnqtpfma6qe4a, 347, 21);
            uint64_t t50 = (uint64_t)(t48 >> (int)n49);
            uint8_t t51 = (uint8_t)t50;
            GM_ST(uint8_t, (((uint8_t *)t46) + (uintptr_t)((uint64_t)7ULL) * 1), t51);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t53 = ((t52 == ((uint64_t)1ULL)));
        if (t53) {
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t55, gm_srcnqtpfma6qe4a, 351, 13);
            uint64_t t56 = gm_l2;
            uint8_t t57 = (uint8_t)t56;
            GM_ST(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)0ULL) * 1), t57);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t59 = ((t58 == ((uint64_t)4ULL)));
        if (t59) {
            void * t60 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t61, gm_srcnqtpfma6qe4a, 355, 13);
            uint64_t t62 = gm_l2;
            uint8_t t63 = (uint8_t)t62;
            GM_ST(uint8_t, (((uint8_t *)t60) + (uintptr_t)((uint64_t)0ULL) * 1), t63);
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t65, gm_srcnqtpfma6qe4a, 356, 13);
            uint64_t t66 = gm_l2;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)8ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcnqtpfma6qe4a, 356, 21);
            uint64_t t68 = (uint64_t)(t66 >> (int)n67);
            uint8_t t69 = (uint8_t)t68;
            GM_ST(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)1ULL) * 1), t69);
            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t71, gm_srcnqtpfma6qe4a, 357, 13);
            uint64_t t72 = gm_l2;
            unsigned __int128 n73 = (unsigned __int128)((uint64_t)16ULL);
            if (n73 >= 64) gm_trap_shift((uint64_t)n73, "u64", gm_srcnqtpfma6qe4a, 357, 21);
            uint64_t t74 = (uint64_t)(t72 >> (int)n73);
            uint8_t t75 = (uint8_t)t74;
            GM_ST(uint8_t, (((uint8_t *)t70) + (uintptr_t)((uint64_t)2ULL) * 1), t75);
            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t77, gm_srcnqtpfma6qe4a, 358, 13);
            uint64_t t78 = gm_l2;
            unsigned __int128 n79 = (unsigned __int128)((uint64_t)24ULL);
            if (n79 >= 64) gm_trap_shift((uint64_t)n79, "u64", gm_srcnqtpfma6qe4a, 358, 21);
            uint64_t t80 = (uint64_t)(t78 >> (int)n79);
            uint8_t t81 = (uint8_t)t80;
            GM_ST(uint8_t, (((uint8_t *)t76) + (uintptr_t)((uint64_t)3ULL) * 1), t81);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    void * t82 = gm_l0;
    gm_b16_8 t83 = gm_l1;
    uint64_t t84 = gm_l2;
    unsigned __int128 t85 = (unsigned __int128)t84;
    gm_f_put_uint_cddin99(t82, t83, t85);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_write_view_pebit6h(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_view_pebit6h F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)1));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_arith32_nhlqegp(uint8_t a0, uint8_t a1, uint8_t a2, uint32_t a3, uint64_t a4, uint64_t a5);
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_arith64_1qgkhf2(uint8_t a0, uint8_t a1, uint8_t a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_bounds_trap_8kujpqq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_bounds_trap_8kujpqq F;
    void * gm_l0; /* m */
    void * gm_l1; /* n */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* len */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 72));
    uint64_t t5 = gm_l2;
    uint64_t t6 = gm_l3;
    gm_t2lqu8jsj511d t7;
    GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t5);
    GM_ST(uint64_t, ((uint8_t *)&t7 + 8), t6);
    gm_b16_8 t8 = gm_f_format_2hd15t9((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t4, t9);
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
extern __attribute__((aligned(4))) uint64_t gm_f_conv_word_5728l0l(gm_t15hmfia7l7vj a0, gm_csfd6et11lk21p a1, gm_csfd6et11lk21p a2, uint64_t a3);
extern __attribute__((aligned(4))) uint8_t gm_f_in_store_irkskh4(void * a0, uint64_t a1);
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_shl_fast_t4v008q(gm_csfd6et11lk21p a0, gm_csfd6et11lk21p a1, uint8_t a2, uint64_t a3, uint64_t a4);
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_shr_fast_a85963d(gm_csfd6et11lk21p a0, gm_csfd6et11lk21p a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_slice_trap_mi62rj9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint64_t a3, gm_tf5srh4mp4b3i a4) {
    struct gm_fr_slice_trap_mi62rj9 F;
    void * gm_l0; /* m */
    void * gm_l1; /* n */
    uint64_t gm_l2; /* lo */
    uint64_t gm_l3; /* hi */
    gm_tf5srh4mp4b3i gm_l4; /* len */
    uint64_t gm_l5; /* l */
    gm_b16_8 gm_l6; /* text */
    GM_STACK_CHECK(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
            gm_l5 = t5;
            uint64_t t6 = gm_l5;
            gm_t4ce0jd3tdro4 t7;
            GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
            gm_b16_8 t8 = gm_f_format_1amnh72((void *)NULL, cx, NULL, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
            gm_l6 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sfqk3rro4g7t0));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(1));
        gm_l6 = t10;
    }
gm_lb1:;
    {
        void * t11 = gm_l0;
        void * t12 = gm_l1;
        gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 72));
        uint64_t t14 = gm_l2;
        uint64_t t15 = gm_l3;
        gm_b16_8 t16 = gm_l6;
        gm_tbccvikg6b96e t17;
        GM_ST(uint64_t, ((uint8_t *)&t17 + 0), t14);
        GM_ST(uint64_t, ((uint8_t *)&t17 + 8), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_3pa9rer((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
        gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t11, t13, t19);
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
extern __attribute__((aligned(4))) uint64_t gm_f_st_rd_pllmvg8(void * a0, void * a1, uint64_t a2, uint32_t a3);
extern __attribute__((aligned(4))) void gm_f_st_wr_lfidc38(void * a0, void * a1, uint64_t a2, uint32_t a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_vm_builtin_hhh2ek5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tj2m9dbh1ekv6 a2, void * a3, void * a4, gm_b16_8 a5) {
    struct gm_fr_vm_builtin_hhh2ek5 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* args */
    gm_tj2m9dbh1ekv6 gm_l2; /* dst */
    void * gm_l3; /* n */
    void * gm_l4; /* regs */
    gm_b16_8 gm_l5; /* ret */
    gm_t15hmfia7l7vj gm_l6; /* op */
    gm_b16_8 gm_l7; /* xs */
    gm_t2lqu8jsj511d gm_l8; /* mk */
    gm_b16_8 gm_l10; /* many */
    gm_b16_8 gm_l11; /* vs */
    uint64_t gm_l12; /* i */
    uint32_t gm_l13; /* r */
    gm_b16_8 gm_l14; /* b */
    uint32_t gm_l15; /* at */
    uint32_t gm_l16; /* size */
    gm_t2doi72kmmlil gm_l17; /* b */
    uint32_t gm_l18; /* at */
    gm_b16_8 gm_l19; /* d */
    gm_b16_8 gm_l20; /* vals */
    gm_t9qkh0rsooc8d gm_l21; /* sop */
    gm_tcfa6l7reoosn gm_l22; /* r */
    gm_t88rcucg1b7uk gm_l23; /* t0 */
    gm_t88rcucg1b7uk gm_l24; /* t1 */
    uint32_t gm_l25; /* r */
    GM_STACK_CHECK(&F, 2264u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tcfa6l7reoosn gm_l26;
    gm_b16_8 gm_l27;
    gm_tcfa6l7reoosn gm_l28;
    gm_tcfa6l7reoosn gm_l29;
    {
        {
            {
                {
                    {
                        void * t46 = gm_l3;
                        uint8_t t47 = GM_LD(uint8_t, (((uint8_t *)t46) + 0));
                        uint8_t t48 = (uint8_t)(t47 == ((uint8_t)1ULL));
                        if (!t48) {
                            goto gm_lb2;
                        }
                        gm_t15hmfia7l7vj t49 = GM_LD(gm_t15hmfia7l7vj, (((uint8_t *)t46) + 8));
                        gm_l6 = t49;
                        gm_b16_8 t50 = GM_LD(gm_b16_8, ((((uint8_t *)t46) + 8) + 16));
                        gm_l7 = t50;
                        {
                            {
                                void * t52 = gm_l0;
                                gm_t2lqu8jsj511d t53 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t52));
                                gm_l8 = t53;
                                gm_b16_8 t54 = gm_f_empty_slice_ijtp9lo();
                                gm_t4d1ka1c3gdt5 t55;
                                for (size_t i56 = 0; i56 < 6; i56++) GM_ST(gm_b16_8, (uint8_t *)&t55 + i56 * 16, t54);
                                F.l9 = t55;
                                gm_b16_8 t57 = gm_f_empty_slice_2p7d2kv();
                                gm_l10 = t57;
                                uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint8_t t59 = (t58 > ((uint64_t)6ULL));
                                if (t59) {
                                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                    gm_b16_8 t61 = gm_f_empty_slice_ijtp9lo();
                                    gm_b16_8 t62 = gm_f_make_fill_f96auc0((void *)NULL, cx, NULL, t60, t61, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5rtoqc4emp)));
                                    if (gm_unw.kind) {
                                        goto gm_ld51_1;
                                    }
                                    gm_l10 = t62;
                                }
                                uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint8_t t64 = (t63 > ((uint64_t)6ULL));
                                if (t64) {
                                    gm_b16_8 t65 = gm_l10;
                                    gm_l11 = t65;
                                } else {
                                    void * t66 = (void *)((uint8_t *)&F.l9);
                                    uint64_t t67 = ((uintptr_t)((uint64_t)6ULL)) - (uintptr_t)((uint64_t)0ULL);
                                    gm_b16_8 t68;
                                    GM_ST(void *, (uint8_t *)&t68, (void *)(((uint8_t *)t66 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                    GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(t67));
                                    gm_l11 = t68;
                                }
                                gm_l12 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t69 = gm_l12;
                                        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                        uint8_t t71 = (t69 < t70);
                                        if (!t71) {
                                            goto gm_lb5;
                                        }
                                        {
                                            void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
                                            uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                            uint64_t t74 = gm_l12;
                                            {
                                                {
                                                    uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)t72) + (uintptr_t)t74 * 12) + 0));
                                                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)0ULL));
                                                    if (!t76) {
                                                        goto gm_lb9;
                                                    }
                                                    uint32_t t77 = GM_LD(uint32_t, ((((uint8_t *)t72) + (uintptr_t)t74 * 12) + 4));
                                                    gm_l13 = t77;
                                                    void * t78 = gm_l0;
                                                    void * t79 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t81 = gm_l12;
                                                    if ((uintptr_t)t81 >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)t81, t80, gm_src7nelggmsos42, 611, 28);
                                                    void * t82 = GM_LD(void *, (((uint8_t *)t79) + (uintptr_t)t81 * 8));
                                                    uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 64));
                                                    gm_b16_8 t84 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t78, t83);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld51_2;
                                                    }
                                                    gm_l14 = t84;
                                                    void * t85 = gm_l0;
                                                    gm_b16_8 t86 = gm_l14;
                                                    void * t87 = gm_l4;
                                                    uint32_t t88 = gm_l13;
                                                    uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)t87) + (uintptr_t)t88 * 8));
                                                    gm_f_wr_word_npte9fs(t85, t86, t89);
                                                    void * t90 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                    uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                    uint64_t t92 = gm_l12;
                                                    if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_src7nelggmsos42, 613, 17);
                                                    gm_b16_8 t93 = gm_l14;
                                                    GM_ST(gm_b16_8, (((uint8_t *)t90) + (uintptr_t)t92 * 16), t93);
                                                    goto gm_lb8;
                                                }
gm_lb9:;
                                                {
                                                    uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t72) + (uintptr_t)t74 * 12) + 0));
                                                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)1ULL));
                                                    if (!t95) {
                                                        goto gm_lb10;
                                                    }
                                                    uint32_t t96 = GM_LD(uint32_t, ((((uint8_t *)t72) + (uintptr_t)t74 * 12) + 4));
                                                    gm_l15 = t96;
                                                    uint32_t t97 = GM_LD(uint32_t, (((((uint8_t *)t72) + (uintptr_t)t74 * 12) + 4) + 4));
                                                    gm_l16 = t97;
                                                    void * t98 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                                    uint64_t t99 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                                    uint64_t t100 = gm_l12;
                                                    if ((uintptr_t)t100 >= (uintptr_t)(t99)) gm_trap_index((uintptr_t)t100, t99, gm_src7nelggmsos42, 615, 34);
                                                    void * t101 = gm_l4;
                                                    uint32_t t102 = gm_l15;
                                                    uint64_t t103 = (uint64_t)t102;
                                                    void * t104 = gm_f_fat_pnqciib(t101, t103);
                                                    uint32_t t105 = gm_l16;
                                                    uint64_t t106 = ((uintptr_t)t105) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t107;
                                                    GM_ST(void *, (uint8_t *)&t107, (void *)(((uint8_t *)t104 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t107 + 8, (uintptr_t)(t106));
                                                    GM_ST(gm_b16_8, (((uint8_t *)t98) + (uintptr_t)t100 * 16), t107);
                                                    goto gm_lb8;
                                                }
gm_lb10:;
                                                gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 609, 9);
                                            }
gm_lb8:;
                                            uint64_t t108 = gm_l12;
                                            uint64_t r109; bool o110 = __builtin_add_overflow(t108, ((uint64_t)1ULL), &r109);
                                            if (o110) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 617, 9);
                                            uint64_t t111 = r109;
                                            gm_l12 = t111;
                                        }
gm_lb7:;
                                    }
                                }
gm_lb5:;
                            }
                            {
                                gm_t2doi72kmmlil t112;
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 1), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 2), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 3), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 4), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 5), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 6), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t112 + 7), ((uint8_t)0ULL));
                                gm_l17 = t112;
                                {
                                    {
                                        uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)1ULL));
                                        if (!t114) {
                                            goto gm_lb12;
                                        }
                                        void * t115 = (void *)((uint8_t *)&gm_l17);
                                        void * t116 = gm_l3;
                                        uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)t116) + 64));
                                        uint64_t t118 = gm_f_us_cuv01fp(t117);
                                        uint64_t t119 = (uintptr_t)((uint64_t)0ULL);
                                        uint64_t t120 = (uintptr_t)t118;
                                        if (t119 > t120 || t120 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t119, t120, ((uint64_t)8ULL), gm_src7nelggmsos42, 621, 20);
                                        uint64_t t121 = ((uintptr_t)t118) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t122;
                                        GM_ST(void *, (uint8_t *)&t122, (void *)(((uint8_t *)t115 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(t121));
                                        gm_l19 = t122;
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t124 = (uint8_t)(t123 == ((uint8_t)0ULL));
                                        if (!t124) {
                                            goto gm_lb13;
                                        }
                                        void * t125 = gm_l3;
                                        uint64_t t126 = GM_LD(uint64_t, (((uint8_t *)t125) + 64));
                                        uint8_t t127 = (t126 <= ((uint64_t)8ULL));
                                        if (t127) {
                                            void * t128 = (void *)((uint8_t *)&gm_l17);
                                            void * t129 = gm_l3;
                                            uint64_t t130 = GM_LD(uint64_t, (((uint8_t *)t129) + 64));
                                            uint64_t t131 = gm_f_us_cuv01fp(t130);
                                            uint64_t t132 = (uintptr_t)((uint64_t)0ULL);
                                            uint64_t t133 = (uintptr_t)t131;
                                            if (t132 > t133 || t133 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t132, t133, ((uint64_t)8ULL), gm_src7nelggmsos42, 622, 35);
                                            uint64_t t134 = ((uintptr_t)t131) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t135;
                                            GM_ST(void *, (uint8_t *)&t135, (void *)(((uint8_t *)t128 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                            GM_ST(uintptr_t, (uint8_t *)&t135 + 8, (uintptr_t)(t134));
                                            gm_l27 = t135;
                                        } else {
                                            void * t136 = gm_l0;
                                            void * t137 = gm_l3;
                                            uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)t137) + 64));
                                            gm_b16_8 t139 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t136, t138);
                                            if (gm_unw.kind) {
                                                goto gm_ld51_2;
                                            }
                                            gm_l27 = t139;
                                        }
                                        gm_b16_8 t140 = gm_l27;
                                        gm_l19 = t140;
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t141 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t142 = (uint8_t)(t141 == ((uint8_t)2ULL));
                                        if (!t142) {
                                            goto gm_lb14;
                                        }
                                        uint32_t t143 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                                        gm_l18 = t143;
                                        void * t144 = gm_l4;
                                        uint32_t t145 = gm_l18;
                                        uint64_t t146 = (uint64_t)t145;
                                        void * t147 = gm_f_fat_pnqciib(t144, t146);
                                        void * t148 = gm_l3;
                                        uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t148) + 64));
                                        uint64_t t150 = gm_f_us_cuv01fp(t149);
                                        uint64_t t151 = ((uintptr_t)t150) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t152;
                                        GM_ST(void *, (uint8_t *)&t152, (void *)(((uint8_t *)t147 + (uintptr_t)((uint64_t)0ULL) * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(t151));
                                        gm_l19 = t152;
                                        goto gm_lb11;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t154 = (uint8_t)(t153 == ((uint8_t)3ULL));
                                        if (!t154) {
                                            goto gm_lb15;
                                        }
                                        gm_b16_8 t155 = gm_l5;
                                        gm_l19 = t155;
                                        goto gm_lb11;
                                    }
gm_lb15:;
                                    gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 620, 10);
                                }
gm_lb11:;
                                void * t156 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                                uint64_t t159 = (uintptr_t)((uint64_t)0ULL);
                                uint64_t t160 = (uintptr_t)t158;
                                if (t159 > t160 || t160 > (uintptr_t)t157) gm_trap_slice(t159, t160, t157, gm_src7nelggmsos42, 626, 13);
                                uint64_t t161 = ((uintptr_t)t158) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t162;
                                GM_ST(void *, (uint8_t *)&t162, (void *)(((uint8_t *)t156 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                GM_ST(uintptr_t, (uint8_t *)&t162 + 8, (uintptr_t)(t161));
                                gm_l20 = t162;
                            }
                            {
                                {
                                    {
                                        {
                                            {
                                                uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t164 = (uint8_t)(t163 == ((uint8_t)78ULL));
                                                if (!t164) {
                                                    goto gm_lb19;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb19:;
                                            {
                                                uint8_t t165 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t166 = (uint8_t)(t165 == ((uint8_t)79ULL));
                                                if (!t166) {
                                                    goto gm_lb20;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb20:;
                                            {
                                                uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t168 = (uint8_t)(t167 == ((uint8_t)80ULL));
                                                if (!t168) {
                                                    goto gm_lb21;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb21:;
                                            {
                                                uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t170 = (uint8_t)(t169 == ((uint8_t)81ULL));
                                                if (!t170) {
                                                    goto gm_lb22;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb22:;
                                            {
                                                uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t172 = (uint8_t)(t171 == ((uint8_t)82ULL));
                                                if (!t172) {
                                                    goto gm_lb23;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb23:;
                                            {
                                                uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t174 = (uint8_t)(t173 == ((uint8_t)83ULL));
                                                if (!t174) {
                                                    goto gm_lb24;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb24:;
                                            {
                                                uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t176 = (uint8_t)(t175 == ((uint8_t)84ULL));
                                                if (!t176) {
                                                    goto gm_lb25;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb25:;
                                            {
                                                uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t178 = (uint8_t)(t177 == ((uint8_t)85ULL));
                                                if (!t178) {
                                                    goto gm_lb26;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb26:;
                                            {
                                                uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t180 = (uint8_t)(t179 == ((uint8_t)86ULL));
                                                if (!t180) {
                                                    goto gm_lb27;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb27:;
                                            {
                                                uint8_t t181 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t182 = (uint8_t)(t181 == ((uint8_t)68ULL));
                                                if (!t182) {
                                                    goto gm_lb28;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb28:;
                                            {
                                                uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t184 = (uint8_t)(t183 == ((uint8_t)69ULL));
                                                if (!t184) {
                                                    goto gm_lb29;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb29:;
                                            {
                                                uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t186 = (uint8_t)(t185 == ((uint8_t)70ULL));
                                                if (!t186) {
                                                    goto gm_lb30;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb30:;
                                            {
                                                uint8_t t187 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t188 = (uint8_t)(t187 == ((uint8_t)71ULL));
                                                if (!t188) {
                                                    goto gm_lb31;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb31:;
                                            {
                                                uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t190 = (uint8_t)(t189 == ((uint8_t)72ULL));
                                                if (!t190) {
                                                    goto gm_lb32;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb32:;
                                            {
                                                uint8_t t191 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t192 = (uint8_t)(t191 == ((uint8_t)74ULL));
                                                if (!t192) {
                                                    goto gm_lb33;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb33:;
                                            {
                                                uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t194 = (uint8_t)(t193 == ((uint8_t)75ULL));
                                                if (!t194) {
                                                    goto gm_lb34;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb34:;
                                            {
                                                uint8_t t195 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t196 = (uint8_t)(t195 == ((uint8_t)73ULL));
                                                if (!t196) {
                                                    goto gm_lb35;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb35:;
                                            {
                                                uint8_t t197 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t198 = (uint8_t)(t197 == ((uint8_t)64ULL));
                                                if (!t198) {
                                                    goto gm_lb36;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb36:;
                                            {
                                                uint8_t t199 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t200 = (uint8_t)(t199 == ((uint8_t)62ULL));
                                                if (!t200) {
                                                    goto gm_lb37;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb37:;
                                            {
                                                uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t202 = (uint8_t)(t201 == ((uint8_t)63ULL));
                                                if (!t202) {
                                                    goto gm_lb38;
                                                }
                                                goto gm_lb18;
                                            }
gm_lb38:;
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        void * t203 = gm_l0;
                                        void * t204 = gm_l3;
                                        gm_tl874t2atnlh3 t205 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t204) + 72));
                                        gm_t15hmfia7l7vj t206 = gm_l6;
                                        gm_b16_8 t207 = gm_l7;
                                        gm_b16_8 t208 = gm_l20;
                                        void * t209 = gm_l3;
                                        gm_t88rcucg1b7uk t210 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t209) + 56));
                                        gm_b16_8 t211 = gm_l19;
                                        gm_f_memory_builtin_9s47dk8((void *)&gm_l28, (void *)NULL, cx, NULL, t203, t205, t206, t207, t208, t210, t211);
                                        if (gm_unw.kind) {
                                            goto gm_ld51_2;
                                        }
                                        uint8_t t212 = (uint8_t)!((((uint8_t *)&gm_l28))[0] != 0);
                                        if (t212) {
                                        } else {
                                            gm_t76123gfet73g t213 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l28) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                            ((uint8_t *)&F.ret)[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t213);
                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                            goto gm_ld51_2;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb17:;
                                    {
                                        uint8_t t214 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                        uint8_t t215 = (uint8_t)(t214 == ((uint8_t)76ULL));
                                        if (!t215) {
                                            goto gm_lb39;
                                        }
                                        gm_t9qkh0rsooc8d t216 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l6) + 4));
                                        gm_l21 = t216;
                                        gm_t9qkh0rsooc8d t217 = gm_l21;
                                        gm_t9qkh0rsooc8d t218;
                                        GM_ST(uint8_t, ((uint8_t *)&t218 + 0), ((uint8_t)47ULL));
                                        gm_t9qkh0rsooc8d t219;
                                        GM_ST(uint8_t, ((uint8_t *)&t219 + 0), ((uint8_t)48ULL));
                                        gm_t9qkh0rsooc8d t220;
                                        GM_ST(uint8_t, ((uint8_t *)&t220 + 0), ((uint8_t)49ULL));
                                        gm_t9qkh0rsooc8d t221;
                                        GM_ST(uint8_t, ((uint8_t *)&t221 + 0), ((uint8_t)50ULL));
                                        gm_t9qkh0rsooc8d t222;
                                        GM_ST(uint8_t, ((uint8_t *)&t222 + 0), ((uint8_t)51ULL));
                                        gm_t9qkh0rsooc8d t223;
                                        GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)52ULL));
                                        gm_t9rbkbpjtolar t224;
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 0), t218);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 1), t219);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 2), t220);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 3), t221);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 4), t222);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t224 + 5), t223);
                                        uint8_t t225 = 0;
                                        if (gm_eqtje7cegoml(((uint8_t *)&t224) + 0, ((uint8_t *)&t217))) t225 = 1;
                                        if (gm_eqtje7cegoml(((uint8_t *)&t224) + 1, ((uint8_t *)&t217))) t225 = 1;
                                        if (gm_eqtje7cegoml(((uint8_t *)&t224) + 2, ((uint8_t *)&t217))) t225 = 1;
                                        if (gm_eqtje7cegoml(((uint8_t *)&t224) + 3, ((uint8_t *)&t217))) t225 = 1;
                                        if (gm_eqtje7cegoml(((uint8_t *)&t224) + 4, ((uint8_t *)&t217))) t225 = 1;
                                        if (gm_eqtje7cegoml(((uint8_t *)&t224) + 5, ((uint8_t *)&t217))) t225 = 1;
                                        uint8_t t226 = (uint8_t)(t225);
                                        if (t226) {
                                            void * t227 = gm_l0;
                                            void * t228 = gm_l3;
                                            gm_tl874t2atnlh3 t229 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t228) + 72));
                                            gm_t9qkh0rsooc8d t230 = gm_l21;
                                            gm_b16_8 t231 = gm_l20;
                                            gm_b16_8 t232 = gm_l19;
                                            gm_f_thread_op_pfli7b1((void *)&gm_l22, (void *)NULL, cx, NULL, t227, t229, t230, t231, t232);
                                            if (gm_unw.kind) {
                                                goto gm_ld51_2;
                                            }
                                        } else {
                                            void * t233 = gm_l0;
                                            void * t234 = gm_l3;
                                            gm_tl874t2atnlh3 t235 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t234) + 72));
                                            gm_t9qkh0rsooc8d t236 = gm_l21;
                                            gm_b16_8 t237 = gm_l7;
                                            gm_b16_8 t238 = gm_l20;
                                            gm_b16_8 t239 = GM_LD(gm_b16_8, ((uint8_t *)&t238));
                                            gm_b16_8 t240 = gm_l19;
                                            gm_f_sys_run_2vqjo3u((void *)&gm_l22, (void *)NULL, cx, NULL, t233, t235, t236, t237, t239, t240);
                                            if (gm_unw.kind) {
                                                goto gm_ld51_2;
                                            }
                                        }
                                        uint8_t t241 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                                        if (t241) {
                                        } else {
                                            gm_t76123gfet73g t242 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l22) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                            ((uint8_t *)&F.ret)[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t242);
                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                            goto gm_ld51_2;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb39:;
                                    {
                                        uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t244 = (t243 > ((uint64_t)0ULL));
                                        if (t244) {
                                            void * t245 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            void * t247 = GM_LD(void *, (((uint8_t *)t245) + (uintptr_t)((uint64_t)0ULL) * 8));
                                            gm_t88rcucg1b7uk t248 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t247) + 56));
                                            gm_l23 = t248;
                                        } else {
                                            void * t249 = gm_l3;
                                            gm_t88rcucg1b7uk t250 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t249) + 56));
                                            gm_l23 = t250;
                                        }
                                        uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                        uint8_t t252 = (t251 > ((uint64_t)1ULL));
                                        if (t252) {
                                            void * t253 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                            uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                            void * t255 = GM_LD(void *, (((uint8_t *)t253) + (uintptr_t)((uint64_t)1ULL) * 8));
                                            gm_t88rcucg1b7uk t256 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t255) + 56));
                                            gm_l24 = t256;
                                        } else {
                                            gm_t88rcucg1b7uk t257 = gm_l23;
                                            gm_l24 = t257;
                                        }
                                        void * t258 = gm_l0;
                                        void * t259 = gm_l3;
                                        gm_tl874t2atnlh3 t260 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t259) + 72));
                                        gm_t15hmfia7l7vj t261 = gm_l6;
                                        void * t262 = gm_l3;
                                        gm_t88rcucg1b7uk t263 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t262) + 56));
                                        gm_t88rcucg1b7uk t264 = gm_l23;
                                        gm_t88rcucg1b7uk t265 = gm_l24;
                                        gm_b16_8 t266 = gm_l20;
                                        gm_b16_8 t267 = gm_l19;
                                        gm_f_apply_builtin_41dffti((void *)&gm_l29, (void *)NULL, cx, NULL, t258, t260, t261, t263, t264, t265, t266, t267);
                                        if (gm_unw.kind) {
                                            goto gm_ld51_2;
                                        }
                                        uint8_t t268 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                                        if (t268) {
                                        } else {
                                            gm_t76123gfet73g t269 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l29) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
                                            ((uint8_t *)&F.ret)[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&F.ret + 8), t269);
                                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                                            goto gm_ld51_2;
                                        }
                                        goto gm_lb16;
                                    }
gm_lb40:;
                                    gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 627, 5);
                                }
gm_lb16:;
                            }
                            {
                                {
                                    {
                                        uint8_t t270 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                        uint8_t t271 = (uint8_t)(t270 == ((uint8_t)1ULL));
                                        if (!t271) {
                                            goto gm_lb42;
                                        }
                                        uint32_t t272 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
                                        gm_l25 = t272;
                                        void * t273 = gm_l4;
                                        uint32_t t274 = gm_l25;
                                        void * t275 = gm_l0;
                                        gm_b16_8 t276 = gm_l19;
                                        gm_b16_8 t277 = GM_LD(gm_b16_8, ((uint8_t *)&t276));
                                        uint64_t t278 = gm_f_rd_word_8flcq6o(t275, t277);
                                        GM_ST(uint64_t, (((uint8_t *)t273) + (uintptr_t)t274 * 8), t278);
                                        goto gm_lb41;
                                    }
gm_lb42:;
                                }
gm_lb41:;
                            }
                        }
                        {
                            {
                                gm_t2cmv53p8kr8d t281 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lt279;
                                }
                                gm_t2cmv53p8kr8d t282 = t281;
                                gm_node wn283 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t282, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                                uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t287 = (t286 > ((uint64_t)0ULL));
                                if (t287) {
                                    gm_b16_8 t288 = gm_l10;
                                    gm_b16_8 t289 = GM_LD(gm_b16_8, ((uint8_t *)&t288));
                                    gm_b0_1 t290 = gm_f_free_ggsg0cj_sb9n84p((void *)NULL, (&wn283), NULL, t289, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khll001s0sb)));
                                }
                            }
gm_lb280:;
we284:;
                            goto gm_ls291;
gm_lt279:;
                            gm_trap("an exit left a deferred statement (§8.8)", gm_src7nelggmsos42, 605, 11);
gm_ls291:;
                        }
                        {
                            void * t293 = gm_l0;
                            gm_t2lqu8jsj511d t294 = gm_l8;
                            gm_f_release_jn5kqdi(t293, GM_CONV(gm_csc7lc6jlkqkuq, t294));
                        }
                        goto gm_ls295;
gm_ld51_2:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            {
                                gm_t2cmv53p8kr8d t298 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lt296;
                                }
                                gm_t2cmv53p8kr8d t299 = t298;
                                gm_node wn300 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t299, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
                                uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t304 = (t303 > ((uint64_t)0ULL));
                                if (t304) {
                                    gm_b16_8 t305 = gm_l10;
                                    gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
                                    gm_b0_1 t307 = gm_f_free_ggsg0cj_sb9n84p((void *)NULL, (&wn300), NULL, t306, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_khll001s0sb)));
                                }
                            }
gm_lb297:;
we301:;
                            goto gm_ls308;
gm_lt296:;
                            gm_trap("an exit left a deferred statement (§8.8)", gm_src7nelggmsos42, 605, 11);
gm_ls308:;
                            gm_unw = gm_saved;
                        }
gm_ld51_1:;
                        {
                            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
                            void * t310 = gm_l0;
                            gm_t2lqu8jsj511d t311 = gm_l8;
                            gm_f_release_jn5kqdi(t310, GM_CONV(gm_csc7lc6jlkqkuq, t311));
                            gm_unw = gm_saved;
                        }
                        goto gm_ll45;
gm_ls295:;
gm_lb3:;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 24, 0);
                        ((uint8_t *)&gm_l26)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l26 + 8), GM_ZERO(gm_b0_1));
                        goto gm_lb1;
                    }
                }
                goto gm_ls312;
gm_ll45:;
                if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741825) {
                gm_unw.kind = GM_NONE; goto gm_lb2; }
                goto gm_ll44;
gm_ls312:;
gm_lb2:;
            }
            {
                void * t313 = gm_l0;
                void * t314 = gm_l3;
                gm_tl874t2atnlh3 t315 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t314) + 72));
                gm_b16_8 t316;
                GM_ST(void *, (uint8_t *)&t316, (void *)(gm_su0q4q446mvpj));
                GM_ST(uintptr_t, (uint8_t *)&t316 + 8, (uintptr_t)(29));
                gm_t76123gfet73g t317;
                gm_f_trap_qh84l9d((void *)&t317, (void *)NULL, cx, NULL, t313, t315, t316);
                if (gm_unw.kind) {
                    goto gm_ll44;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t317);
                goto gm_fdone;
                gm_l26 = GM_ZERO(gm_tcfa6l7reoosn);
            }
        }
        goto gm_ls318;
gm_ll44:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1073741824) {
        gm_unw.kind = GM_NONE; goto gm_lb1; }
        goto gm_lad;
gm_ls318:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l26), 32);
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
__attribute__((aligned(4))) void gm_f_vm_call_4qtucni(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, uint32_t a3, gm_b16_8 a4, gm_tj2m9dbh1ekv6 a5, void * a6, void * a7, gm_b16_8 a8) {
    struct gm_fr_vm_call_4qtucni F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    void * gm_l2; /* caller */
    uint32_t gm_l3; /* f */
    gm_b16_8 gm_l4; /* args */
    gm_tj2m9dbh1ekv6 gm_l5; /* dst */
    void * gm_l6; /* n */
    void * gm_l7; /* regs */
    gm_b16_8 gm_l8; /* ret */
    void * gm_l9; /* info */
    void * gm_l10; /* code */
    gm_t2lqu8jsj511d gm_l11; /* mk */
    gm_b16_8 gm_l12; /* store */
    gm_t2doi72kmmlil gm_l13; /* b */
    uint8_t gm_l14; /* direct */
    gm_b16_8 gm_l15; /* d */
    void * gm_l16; /* callee */
    gm_tcfa6l7reoosn gm_l17; /* r */
    uint64_t gm_l18; /* id */
    gm_t76123gfet73g gm_l19; /* fl */
    uint64_t gm_l20; /* frame */
    void * gm_l21; /* t */
    uint32_t gm_l22; /* rr */
    GM_STACK_CHECK(&F, 1361u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_l8 = a8;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    void * t8 = gm_l0;
    uint32_t t9 = gm_l3;
    void * t10 = gm_f_fn_info_hocist4((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t10;
    void * t11 = gm_l9;
    uint8_t t12 = (uint8_t)(GM_LD(void *, (((uint8_t *)t11) + 48)) != 0);
    if (t12) {
        void * t13 = GM_LD(void *, (((uint8_t *)t11) + 48));
        gm_l10 = t13;
    } else {
        void * t14 = gm_l0;
        void * t15 = gm_l2;
        uint32_t t16 = gm_l3;
        uint32_t t17 = gm_l1;
        gm_t5lf9i3n1r3co t18;
        memset(&t18, 0, sizeof t18);
        gm_th2lqbo77pvsc t19;
        memset(&t19, 0, sizeof t19);
        gm_b16_8 t20 = gm_l4;
        gm_tj2m9dbh1ekv6 t21 = gm_l5;
        void * t22 = gm_l6;
        void * t23 = gm_l7;
        gm_b16_8 t24 = gm_l8;
        gm_f_vm_invoke_lblrnek((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t14, t15, t16, ((void *)0), t17, &t18, ((uint8_t)0), &t19, t20, t21, t22, t23, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t25 = gm_l9;
    uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t25) + 16));
    if (t26) {
        gm_l28 = ((uint8_t)1);
    } else {
        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        void * t28 = gm_l9;
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 8));
        uint8_t t30 = (!(t27 == t29));
        gm_l28 = t30;
    }
    uint8_t t31 = gm_l28;
    if (t31) {
        gm_l27 = ((uint8_t)1);
    } else {
        void * t32 = gm_l9;
        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 136));
        uint8_t t34 = (t33 > ((uint64_t)1073741824ULL));
        gm_l27 = t34;
    }
    uint8_t t35 = gm_l27;
    if (t35) {
        gm_l26 = ((uint8_t)1);
    } else {
        void * t36 = gm_l0;
        uint32_t t37 = GM_LD(uint32_t, (((uint8_t *)t36) + 672));
        uint8_t t38 = (t37 >= ((uint32_t)200000ULL));
        gm_l26 = t38;
    }
    uint8_t t39 = gm_l26;
    if (t39) {
        gm_l25 = ((uint8_t)1);
    } else {
        uint64_t t40 = gm_f_stack_position_cf6599d();
        void * t41 = gm_l0;
        uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 680));
        uint8_t t43 = (t40 < t42);
        gm_l25 = t43;
    }
    uint8_t t44 = gm_l25;
    if (t44) {
        gm_l24 = ((uint8_t)1);
    } else {
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 1192));
        uint64_t t47 = (uint64_t)~((uint64_t)0ULL);
        uint8_t t48 = (!(t46 == t47));
        gm_l24 = t48;
    }
    uint8_t t49 = gm_l24;
    if (t49) {
        gm_l23 = ((uint8_t)1);
    } else {
        void * t50 = gm_l0;
        uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t50) + 1600) + 8));
        uint8_t t52 = (t51 > ((uint64_t)1ULL));
        gm_l23 = t52;
    }
    uint8_t t53 = gm_l23;
    if (t53) {
        void * t54 = gm_l0;
        void * t55 = gm_l2;
        uint32_t t56 = gm_l3;
        uint32_t t57 = gm_l1;
        gm_t5lf9i3n1r3co t58;
        memset(&t58, 0, sizeof t58);
        gm_th2lqbo77pvsc t59;
        memset(&t59, 0, sizeof t59);
        gm_b16_8 t60 = gm_l4;
        gm_tj2m9dbh1ekv6 t61 = gm_l5;
        void * t62 = gm_l6;
        void * t63 = gm_l7;
        gm_b16_8 t64 = gm_l8;
        gm_f_vm_invoke_lblrnek((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t54, t55, t56, ((void *)0), t57, &t58, ((uint8_t)0), &t59, t60, t61, t62, t63, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t65 = gm_l0;
    gm_t2lqu8jsj511d t66 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t65));
    gm_l11 = t66;
    void * t67 = gm_l0;
    void * t68 = gm_l9;
    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 56));
    gm_b16_8 t70 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t67, t69);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t70;
    void * t71 = gm_l0;
    void * t72 = gm_l9;
    gm_b16_8 t73 = gm_l4;
    void * t74 = gm_l7;
    gm_b16_8 t75 = gm_l12;
    gm_f_vm_put_args_80mc3gd(t71, t72, ((uint64_t)0ULL), t73, t74, t75);
    gm_t2doi72kmmlil t76;
    GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t76 + 1), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t76 + 2), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t76 + 3), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t76 + 4), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t76 + 5), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t76 + 6), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t76 + 7), ((uint8_t)0ULL));
    gm_l13 = t76;
    void * t77 = gm_l0;
    void * t78 = gm_l2;
    gm_tj2m9dbh1ekv6 t79 = gm_l5;
    void * t80 = gm_l7;
    uint8_t t81 = gm_f_vm_direct_ohkr6nl(t77, t78, t79, t80);
    gm_l14 = t81;
    void * t82 = gm_l0;
    gm_tj2m9dbh1ekv6 t83 = gm_l5;
    uint8_t t84 = gm_l14;
    void * t85 = gm_l6;
    void * t86 = gm_l7;
    gm_b16_8 t87 = gm_l8;
    void * t88 = (void *)((uint8_t *)&gm_l13);
    uint64_t t89 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t90;
    GM_ST(void *, (uint8_t *)&t90, (void *)(((uint8_t *)t88 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(t89));
    gm_b16_8 t91 = gm_f_vm_dest_oijke4d((void *)NULL, cx, NULL, t82, t83, t84, t85, t86, t87, t90);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l15 = t91;
    void * t92 = gm_l0;
    uint32_t t93 = gm_l3;
    void * t94 = gm_l9;
    gm_b16_8 t95 = gm_l15;
    gm_b16_8 t96 = gm_l12;
    void * t97 = gm_f_new_frame_vgm56mt((void *)NULL, cx, NULL, t92, t93, t94, t95, ((void *)0), t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t97;
    void * t98 = gm_l0;
    void * t99 = gm_l0;
    uint32_t t100 = GM_LD(uint32_t, (((uint8_t *)t99) + 672));
    uint32_t r101; bool o102 = __builtin_add_overflow(t100, ((uint32_t)1ULL), &r101);
    if (o102) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 451, 5);
    uint32_t t103 = r101;
    GM_ST(uint32_t, (((uint8_t *)t98) + 672), t103);
    {
        void * t104 = gm_l0;
        void * t105 = gm_l16;
        uint32_t t106 = gm_l1;
        gm_tbl8il92l97ut t107;
        GM_ST(uint32_t, (uint8_t *)&t107 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t107 + 0), t105);
        GM_ST(uint32_t, ((uint8_t *)&t107 + 8), t106);
        void * t108 = gm_l10;
        gm_b16_8 t109 = gm_l15;
        gm_f_vm_run_j1mlbuk((void *)&gm_l17, (void *)NULL, cx, NULL, t104, t107, t108, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t110 = gm_l0;
    void * t111 = gm_l0;
    uint32_t t112 = GM_LD(uint32_t, (((uint8_t *)t111) + 672));
    uint32_t x115 = t112;
    uint32_t r113 = (uint32_t)(x115 - ((uint32_t)1ULL)); bool o114 = r113 > x115;
    if (o114) gm_trap("integer overflow in `-`", gm_src7nelggmsos42, 453, 5);
    uint32_t t116 = r113;
    GM_ST(uint32_t, (((uint8_t *)t110) + 672), t116);
    void * t117 = gm_l16;
    uint64_t t118 = GM_LD(uint64_t, ((uint8_t *)t117));
    gm_l18 = t118;
    void * t119 = gm_l0;
    void * t120 = gm_l16;
    gm_b0_1 t121 = gm_f_end_frame_cetr4jh((void *)NULL, cx, NULL, t119, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t122 = gm_l0;
    gm_t2lqu8jsj511d t123 = gm_l11;
    gm_f_release_jn5kqdi(t122, GM_CONV(gm_csc7lc6jlkqkuq, t123));
    uint8_t t124 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
    if (t124) {
    } else {
        memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l17) + 8), 24);
        {
            {
                uint8_t t125 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                uint8_t t126 = (uint8_t)(t125 == ((uint8_t)2ULL));
                if (!t126) {
                    goto gm_lb2;
                }
                uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                gm_l20 = t127;
                uint64_t t128 = gm_l20;
                uint64_t t129 = gm_l18;
                uint8_t t130 = ((t128 == t129));
                if (!t130) {
                    goto gm_lb2;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                {
                    uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 0));
                    uint8_t t132 = (uint8_t)(t131 == ((uint8_t)4ULL));
                    if (!t132) {
                        goto gm_lb4;
                    }
                    void * t133 = GM_LD(void *, (((uint8_t *)&gm_l19) + 8));
                    gm_l21 = t133;
                    void * t134 = gm_l0;
                    gm_t9qkh0rsooc8d t135 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t134) + 16));
                    uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&t135) + 0));
                    uint8_t t137 = (uint8_t)((t136 == ((uint8_t)0ULL)));
                    if (!t137) {
                        goto gm_lb4;
                    }
                    void * t138 = gm_l21;
                    void * t139 = (void *)(((uint8_t *)t138) + 32);
                    uint32_t t140 = gm_l3;
                    void * t141 = gm_l6;
                    gm_tl874t2atnlh3 t142 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t141) + 72));
                    gm_t9d4sf0vqn7dt t143;
                    GM_ST(uint32_t, ((uint8_t *)&t143 + 0), t140);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t143 + 4), t142);
                    gm_t9qkh0rsooc8d t144;
                    GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)0ULL));
                    gm_b0_1 t145 = gm_f_push_t8up8j4_2((void *)NULL, cx, NULL, t139, t143);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                gm_t76123gfet73g t146 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l19));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t146);
                goto gm_fdone;
            }
        }
gm_lb1:;
    }
    {
        {
            uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t148 = (uint8_t)(t147 == ((uint8_t)1ULL));
            if (!t148) {
                goto gm_lb6;
            }
            uint32_t t149 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 4));
            gm_l22 = t149;
            uint8_t t150 = gm_l14;
            uint8_t t151 = (uint8_t)!t150;
            if (!t151) {
                goto gm_lb6;
            }
            void * t152 = gm_l7;
            uint32_t t153 = gm_l22;
            void * t154 = gm_l0;
            gm_b16_8 t155 = gm_l15;
            gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&t155));
            uint64_t t157 = gm_f_rd_word_8flcq6o(t154, t156);
            GM_ST(uint64_t, (((uint8_t *)t152) + (uintptr_t)t153 * 8), t157);
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_vm_call_value_1i7jpa4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, uint32_t a3, void * a4, gm_b16_8 a5, gm_tj2m9dbh1ekv6 a6, void * a7, void * a8, gm_b16_8 a9) {
    struct gm_fr_vm_call_value_1i7jpa4 F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    void * gm_l2; /* caller */
    uint32_t gm_l3; /* at */
    void * gm_l4; /* callee */
    gm_b16_8 gm_l5; /* args */
    gm_tj2m9dbh1ekv6 gm_l6; /* dst */
    void * gm_l7; /* n */
    void * gm_l8; /* regs */
    gm_b16_8 gm_l9; /* ret */
    gm_b16_8 gm_l10; /* cv */
    uint32_t gm_l12; /* f */
    void * gm_l13; /* env */
    uint32_t gm_l14; /* ctx */
    uint32_t gm_l15; /* base */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_tiilmfd16v3fc gm_l18; /* eff */
    uint32_t gm_l19; /* k */
    gm_tcfa6l7reoosn gm_l21; /* r */
    uint64_t gm_l22; /* addr */
    uint32_t gm_l23; /* f */
    GM_STACK_CHECK(&F, 1363u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_l8 = a8;
    gm_l9 = a9;
    gm_tlehlk3mrhb8h gm_l24;
    gm_t9805qtonbsag gm_l25;
    gm_t9805qtonbsag gm_l26;
    void * t9 = gm_l8;
    uint32_t t10 = gm_l3;
    uint64_t t11 = (uint64_t)t10;
    void * t12 = gm_f_fat_pnqciib(t9, t11);
    void * t13 = gm_l4;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 64));
    uint64_t t15 = gm_f_us_cuv01fp(t14);
    uint64_t t16 = ((uintptr_t)t15) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(((uint8_t *)t12 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(t16));
    gm_l10 = t17;
    {
        {
            {
                void * t18 = gm_l0;
                void * t19 = gm_l4;
                gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t19) + 56));
                gm_f_kind_htv6093((void *)&gm_l24, t18, GM_CONV(gm_csguankko4lmhd, t20));
            }
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)15ULL));
            if (!t22) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l11), (((uint8_t *)&gm_l24) + 8), 48);
            }
            void * t23 = gm_l0;
            void * t24 = gm_l0;
            gm_b16_8 t25 = gm_l10;
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
            uint64_t t27 = gm_f_word_o2rcrhs(t24, t26, ((uint64_t)0ULL));
            gm_t9805qtonbsag t28 = gm_f_fn_from_addr_7a6bpqd(t23, t27);
            gm_l25 = t28;
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l25))[4] != 0);
            if (t29) {
                uint32_t t30 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                gm_l12 = t30;
            } else {
                void * t31 = gm_l0;
                void * t32 = gm_l7;
                gm_tl874t2atnlh3 t33 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t32) + 72));
                gm_b16_8 t34;
                GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s3p4vlg0qjpu0));
                GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(45));
                gm_t76123gfet73g t35;
                gm_f_trap_qh84l9d((void *)&t35, (void *)NULL, cx, NULL, t31, t33, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t35);
                goto gm_fdone;
            }
            void * t36 = gm_l0;
            void * t37 = gm_l0;
            gm_b16_8 t38 = gm_l10;
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            uint64_t t40 = gm_f_word_o2rcrhs(t37, t39, ((uint64_t)1ULL));
            void * t41 = gm_f_frame_of_dgl92on(t36, t40);
            gm_l13 = t41;
            void * t42 = gm_l0;
            gm_b16_8 t43 = gm_l10;
            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&t43));
            uint64_t t45 = gm_f_word_o2rcrhs(t42, t44, ((uint64_t)2ULL));
            if (!((uint64_t)(t45) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nelggmsos42, 523, 16);
            uint32_t t46 = (uint32_t)t45;
            gm_l14 = t46;
            uint32_t t47 = gm_l14;
            gm_l15 = t47;
            gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 24));
            gm_l16 = t48;
            gm_l17 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t49 = gm_l17;
                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                    uint8_t t51 = (t49 < t50);
                    if (!t51) {
                        goto gm_lb3;
                    }
                    {
                        void * t52 = GM_LD(void *, ((uint8_t *)&gm_l16));
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                        uint64_t t54 = gm_l17;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&gm_l18), (((uint8_t *)t52) + (uintptr_t)t54 * 24), 24);
                                }
                                void * t55 = gm_l0;
                                uint32_t t56 = gm_l1;
                                void * t57 = (void *)((uint8_t *)&gm_l18);
                                uint32_t t58 = gm_f_find_ctx_1elkgc2(t55, t56, t57);
                                gm_l19 = t58;
                                uint32_t t59 = gm_l19;
                                uint8_t t60 = ((t59 == ((uint32_t)0ULL)));
                                if (t60) {
                                    goto gm_lb5;
                                }
                                {
                                    void * t61 = gm_l0;
                                    void * t62 = GM_LD(void *, (((uint8_t *)t61) + 520));
                                    uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 520) + 8));
                                    uint32_t t64 = gm_l19;
                                    uint64_t t65 = (uint64_t)t64;
                                    uint64_t t66 = gm_f_us_cuv01fp(t65);
                                    if ((uintptr_t)t66 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t66, t63, gm_src7nelggmsos42, 529, 21);
                                    memmove(((uint8_t *)&F.l20), (((uint8_t *)t62) + (uintptr_t)t66 * 112), 112);
                                }
                                {
                                    void * t67 = gm_l0;
                                    uint32_t t68 = gm_l14;
                                    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&F.l20) + 80));
                                    uint32_t t70 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 88));
                                    void * t71 = GM_LD(void *, (((uint8_t *)&F.l20) + 96));
                                    uint32_t t72 = gm_f_push_ctx_1rv0jgf((void *)NULL, cx, NULL, t67, t68, &(*(gm_tiilmfd16v3fc *)(((uint8_t *)&F.l20) + 8)), &(*(gm_tte9vgf6noic9 *)(((uint8_t *)&F.l20) + 32)), t69, t70, t71);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l14 = t72;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 526, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t73 = gm_l17;
                    uint64_t t74 = (uint64_t)((uint64_t)t73 + (uint64_t)((uint64_t)1ULL));
                    gm_l17 = t74;
                }
            }
gm_lb3:;
            {
                void * t75 = gm_l0;
                void * t76 = gm_l2;
                uint32_t t77 = gm_l12;
                void * t78 = gm_l13;
                uint32_t t79 = gm_l14;
                gm_t5lf9i3n1r3co t80;
                memset(&t80, 0, sizeof t80);
                gm_th2lqbo77pvsc t81;
                memset(&t81, 0, sizeof t81);
                gm_b16_8 t82 = gm_l5;
                gm_tj2m9dbh1ekv6 t83 = gm_l6;
                void * t84 = gm_l7;
                void * t85 = gm_l8;
                gm_b16_8 t86 = gm_l9;
                gm_f_vm_invoke_lblrnek((void *)&gm_l21, (void *)NULL, cx, NULL, t75, t76, t77, t78, t79, &t80, ((uint8_t)0), &t81, t82, t83, t84, t85, t86);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t87 = gm_l0;
            uint32_t t88 = gm_l14;
            uint32_t t89 = gm_l15;
            gm_b0_1 t90 = gm_f_pop_ctx_jivp36j((void *)NULL, cx, NULL, t87, t88, t89);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                memmove(gm_out, ((uint8_t *)&gm_l21), 32);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t91 = gm_l0;
    gm_b16_8 t92 = gm_l10;
    gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&t92));
    uint64_t t94 = gm_f_ptr_of_b77b4c9(t91, t93);
    gm_l22 = t94;
    uint64_t t95 = gm_l22;
    uint8_t t96 = ((t95 == ((uint64_t)0ULL)));
    if (t96) {
        void * t97 = gm_l0;
        void * t98 = gm_l7;
        gm_tl874t2atnlh3 t99 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t98) + 72));
        gm_b16_8 t100;
        GM_ST(void *, (uint8_t *)&t100, (void *)(gm_sq5khm5l62ens));
        GM_ST(uintptr_t, (uint8_t *)&t100 + 8, (uintptr_t)(36));
        gm_t76123gfet73g t101;
        gm_f_trap_qh84l9d((void *)&t101, (void *)NULL, cx, NULL, t97, t99, t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t101);
        goto gm_fdone;
    }
    void * t102 = gm_l0;
    uint64_t t103 = gm_l22;
    gm_t9805qtonbsag t104 = gm_f_fn_from_addr_7a6bpqd(t102, t103);
    gm_l26 = t104;
    uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l26))[4] != 0);
    if (t105) {
        uint32_t t106 = GM_LD(uint32_t, ((uint8_t *)&gm_l26));
        gm_l23 = t106;
    } else {
        void * t107 = gm_l0;
        void * t108 = gm_l7;
        gm_tl874t2atnlh3 t109 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t108) + 72));
        uint64_t t110 = gm_l22;
        gm_t4ce0jd3tdro4 t111;
        GM_ST(uint64_t, ((uint8_t *)&t111 + 0), t110);
        gm_b16_8 t112 = gm_f_format_k34396d((void *)NULL, cx, NULL, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&t112));
        gm_t76123gfet73g t114;
        gm_f_trap_qh84l9d((void *)&t114, (void *)NULL, cx, NULL, t107, t109, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t114);
        goto gm_fdone;
    }
    {
        void * t115 = gm_l0;
        void * t116 = gm_l2;
        uint32_t t117 = gm_l23;
        uint32_t t118 = gm_l1;
        gm_t5lf9i3n1r3co t119;
        memset(&t119, 0, sizeof t119);
        gm_th2lqbo77pvsc t120;
        memset(&t120, 0, sizeof t120);
        gm_b16_8 t121 = gm_l5;
        gm_tj2m9dbh1ekv6 t122 = gm_l6;
        void * t123 = gm_l7;
        void * t124 = gm_l8;
        gm_b16_8 t125 = gm_l9;
        gm_f_vm_invoke_lblrnek((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t115, t116, t117, ((void *)0), t118, &t119, ((uint8_t)0), &t120, t121, t122, t123, t124, t125);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_vm_cx_leave_jf4mqal(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_vm_cx_restore_2jns8vt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint32_t a3);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_vm_dest_oijke4d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tj2m9dbh1ekv6 a1, uint8_t a2, void * a3, void * a4, gm_b16_8 a5, gm_b16_8 a6);
extern __attribute__((aligned(4))) uint8_t gm_f_vm_direct_ohkr6nl(void * a0, void * a1, gm_tj2m9dbh1ekv6 a2, void * a3);
__attribute__((aligned(4))) void gm_f_vm_flow_ihcr2gm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, void * a4, void * a5, const void * a6) {
    struct gm_fr_vm_flow_ihcr2gm F;
    void * gm_l0; /* m */
    void * gm_l1; /* act */
    uint32_t gm_l2; /* base */
    uint64_t gm_l3; /* dbase */
    void * gm_l4; /* code */
    void * gm_l5; /* regs */
    gm_t76123gfet73g gm_l6; /* f */
    void * gm_l7; /* fr */
    uint64_t gm_l8; /* frame */
    uint32_t gm_l9; /* label */
    uint64_t gm_l10; /* frame */
    uint32_t gm_l11; /* label */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    GM_STACK_CHECK(&F, 687u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    memcpy(&gm_l6, a6, sizeof gm_l6);
    gm_tcfa6l7reoosn gm_l15;
    uint32_t gm_l16;
    uint8_t gm_l17;
    gm_tcfa6l7reoosn gm_l18;
    void * t17 = gm_l1;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    gm_l7 = t18;
    {
        {
            {
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)0ULL));
                    if (!t20) {
                        goto gm_lb4;
                    }
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    gm_l8 = t21;
                    uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)&gm_l6) + 8) + 8));
                    gm_l9 = t22;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)1ULL));
                    if (!t24) {
                        goto gm_lb5;
                    }
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    gm_l8 = t25;
                    uint32_t t26 = GM_LD(uint32_t, ((((uint8_t *)&gm_l6) + 8) + 8));
                    gm_l9 = t26;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            uint64_t t27 = gm_l8;
            void * t28 = gm_l7;
            uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)t28));
            uint8_t t30 = ((t27 == t29));
            if (t30) {
                void * t31 = gm_l4;
                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 128));
                gm_l12 = t32;
                gm_l13 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t33 = gm_l13;
                        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint8_t t35 = (t33 < t34);
                        if (!t35) {
                            goto gm_lb6;
                        }
                        {
                            void * t36 = GM_LD(void *, ((uint8_t *)&gm_l12));
                            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint64_t t38 = gm_l13;
                            {
                                {
                                    memmove(((uint8_t *)&F.l14), (((uint8_t *)t36) + (uintptr_t)t38 * 40), 40);
                                    uint32_t t39 = GM_LD(uint32_t, ((uint8_t *)&F.l14));
                                    uint32_t t40 = gm_l9;
                                    uint8_t t41 = ((t39 == t40));
                                    if (t41) {
                                        uint32_t t42 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 12));
                                        uint8_t t43 = (!(t42 == ((uint32_t)4294967295ULL)));
                                        if (t43) {
                                            void * t44 = gm_l0;
                                            void * t45 = gm_l1;
                                            gm_tbl8il92l97ut t46 = GM_LD(gm_tbl8il92l97ut, ((uint8_t *)t45));
                                            void * t47 = gm_l5;
                                            uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 12));
                                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t47) + (uintptr_t)t48 * 8));
                                            uint64_t t50 = gm_f_us_cuv01fp(t49);
                                            gm_f_vm_unwind_vjclrtt((void *)&gm_l15, (void *)NULL, cx, NULL, t44, t46, t50, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t51 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                                            if (t51) {
                                            } else {
                                                gm_t76123gfet73g t52 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l15) + 8));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                                                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t52);
                                                goto gm_fdone;
                                            }
                                        }
                                        uint32_t t53 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 20));
                                        uint8_t t54 = (!(t53 == ((uint32_t)4294967295ULL)));
                                        if (t54) {
                                            void * t55 = gm_l0;
                                            void * t56 = gm_l1;
                                            void * t57 = gm_l5;
                                            uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 20));
                                            gm_b0_1 t59 = gm_f_vm_cx_restore_2jns8vt((void *)NULL, cx, NULL, t55, t56, t57, t58);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        {
                                            {
                                                uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                                                uint8_t t61 = (uint8_t)(t60 == ((uint8_t)0ULL));
                                                if (!t61) {
                                                    goto gm_lb12;
                                                }
                                                gm_l17 = ((uint8_t)1);
                                                goto gm_lb11;
                                            }
gm_lb12:;
                                            {
                                                gm_l17 = ((uint8_t)0);
                                                goto gm_lb11;
                                            }
gm_lb13:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 365, 41);
                                        }
gm_lb11:;
                                        uint8_t t62 = gm_l17;
                                        if (t62) {
                                            uint32_t t63 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 4));
                                            gm_l16 = t63;
                                        } else {
                                            uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)&F.l14) + 8));
                                            gm_l16 = t64;
                                        }
                                        uint32_t t65 = gm_l16;
                                        uint64_t t66 = (uint64_t)t65;
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                                        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t66);
                                        goto gm_fdone;
                                    }
                                    goto gm_lb9;
                                }
gm_lb10:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 361, 17);
                            }
gm_lb9:;
                        }
gm_lb8:;
                        uint64_t t67 = gm_l13;
                        uint64_t t68 = (uint64_t)((uint64_t)t67 + (uint64_t)((uint64_t)1ULL));
                        gm_l13 = t68;
                    }
                }
gm_lb6:;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)4ULL));
            if (!t70) {
                goto gm_lb14;
            }
            void * t71 = gm_l0;
            void * t72 = gm_l1;
            uint32_t t73 = gm_l2;
            gm_b0_1 t74 = gm_f_vm_cx_leave_jf4mqal((void *)NULL, cx, NULL, t71, t72, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                gm_t76123gfet73g t75 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l6));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t75);
                goto gm_fdone;
            }
        }
gm_lb14:;
        {
            goto gm_lb1;
        }
gm_lb15:;
        gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 358, 5);
    }
gm_lb1:;
    void * t76 = gm_l7;
    uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t76) + 136) + 8));
    uint64_t t78 = gm_l3;
    uint8_t t79 = (t77 > t78);
    if (t79) {
        {
            void * t80 = gm_l0;
            void * t81 = gm_l1;
            gm_tbl8il92l97ut t82 = GM_LD(gm_tbl8il92l97ut, ((uint8_t *)t81));
            uint64_t t83 = gm_l3;
            void * t84 = gm_l7;
            uint8_t t85 = gm_f_errdefers_run_kn2msce(t84, &(*(gm_t76123gfet73g *)((uint8_t *)&gm_l6)));
            gm_f_vm_unwind_vjclrtt((void *)&gm_l18, (void *)NULL, cx, NULL, t80, t82, t83, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
        if (t86) {
        } else {
            gm_t76123gfet73g t87 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l18) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t87);
            goto gm_fdone;
        }
    }
    void * t88 = gm_l0;
    void * t89 = gm_l1;
    uint32_t t90 = gm_l2;
    gm_b0_1 t91 = gm_f_vm_cx_leave_jf4mqal((void *)NULL, cx, NULL, t88, t89, t90);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_t76123gfet73g t92 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l6));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t92);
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
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_framed_2rvc146(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, void * a3, uint64_t a4) {
    struct gm_fr_vm_framed_2rvc146 F;
    void * gm_l0; /* m */
    void * gm_l1; /* act */
    void * gm_l2; /* code */
    void * gm_l3; /* regs */
    uint64_t gm_l4; /* pc */
    void * gm_l5; /* fr */
    gm_tbl8il92l97ut gm_l6; /* a */
    uint32_t gm_l7; /* r */
    uint32_t gm_l8; /* local */
    uint32_t gm_l9; /* off */
    uint32_t gm_l10; /* size */
    uint64_t gm_l11; /* i */
    gm_t0m68qtp7uj1u gm_l12; /* x */
    uint64_t gm_l13; /* i */
    uint64_t gm_l14; /* v */
    gm_t2doi72kmmlil gm_l15; /* b */
    gm_b16_8 gm_l16; /* d */
    uint32_t gm_l17; /* r */
    uint32_t gm_l18; /* local */
    void * gm_l19; /* n */
    uint32_t gm_l20; /* r */
    uint8_t gm_l21; /* is_err */
    void * gm_l22; /* sub */
    gm_tl874t2atnlh3 gm_l23; /* span */
    void * gm_l24; /* g */
    void * gm_l25; /* x */
    void * gm_l26; /* x */
    uint32_t gm_l27; /* r */
    uint32_t gm_l28; /* r */
    uint32_t gm_l29; /* r */
    gm_taohonfcrgrgb gm_l30; /* x */
    uint32_t gm_l31; /* at */
    uint32_t gm_l32; /* f */
    gm_b16_8 gm_l33; /* d */
    uint32_t gm_l34; /* id */
    uint32_t gm_l35; /* at */
    uint32_t gm_l36; /* label */
    uint64_t gm_l38; /* o */
    gm_b16_8 gm_l39; /* hb */
    GM_STACK_CHECK(&F, 2521u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_t833u93mr4iob gm_l40;
    gm_tcfa6l7reoosn gm_l41;
    gm_t833u93mr4iob gm_l42;
    gm_tcfa6l7reoosn gm_l43;
    gm_tcfa6l7reoosn gm_l44;
    gm_tcfa6l7reoosn gm_l45;
    gm_tcfa6l7reoosn gm_l46;
    {
        void * t18 = gm_l1;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        gm_l5 = t19;
        void * t20 = gm_l1;
        gm_tbl8il92l97ut t21 = GM_LD(gm_tbl8il92l97ut, ((uint8_t *)t20));
        gm_l6 = t21;
        void * t22 = gm_l2;
        void * t23 = GM_LD(void *, ((uint8_t *)t22));
        uint64_t t24 = gm_l4;
        {
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)1ULL));
                    if (!t26) {
                        goto gm_lb2;
                    }
                    uint32_t t27 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l7 = t27;
                    uint32_t t28 = GM_LD(uint32_t, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 4));
                    gm_l8 = t28;
                    uint32_t t29 = GM_LD(uint32_t, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 8));
                    gm_l9 = t29;
                    uint32_t t30 = GM_LD(uint32_t, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 12));
                    gm_l10 = t30;
                    uint32_t t31 = gm_l8;
                    uint64_t t32 = (uint64_t)t31;
                    gm_l11 = t32;
                    void * t33 = gm_l5;
                    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 64));
                    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 64) + 8));
                    uint64_t t36 = gm_l11;
                    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_src7nelggmsos42, 219, 16);
                    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t34) + (uintptr_t)t36 * 8));
                    uint8_t t38 = (!(t37 == ((uint64_t)0ULL)));
                    if (t38) {
                        void * t39 = gm_l3;
                        uint32_t t40 = gm_l7;
                        void * t41 = gm_l0;
                        gm_tl874t2atnlh3 t42 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        void * t43 = gm_l5;
                        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 64));
                        uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 64) + 8));
                        uint64_t t46 = gm_l11;
                        if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_src7nelggmsos42, 220, 57);
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)t44) + (uintptr_t)t46 * 8));
                        void * t48 = gm_l5;
                        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 16));
                        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 96));
                        uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 96) + 8));
                        uint64_t t52 = gm_l11;
                        if ((uintptr_t)t52 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t52, t51, gm_src7nelggmsos42, 220, 68);
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t50) + (uintptr_t)t52 * 8));
                        uint32_t t54 = gm_l10;
                        uint64_t t55 = (uint64_t)t54;
                        gm_f_load_word_ud3iuha((void *)&gm_l40, (void *)NULL, cx, NULL, t41, t42, t47, t53, t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t56 = (uint8_t)!((((uint8_t *)&gm_l40))[0] != 0);
                        if (t56) {
                        } else {
                            gm_t76123gfet73g t57 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l40) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t57);
                            goto gm_fdone;
                        }
                        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                        GM_ST(uint64_t, (((uint8_t *)t39) + (uintptr_t)t40 * 8), t58);
                    } else {
                        void * t59 = gm_l3;
                        uint32_t t60 = gm_l7;
                        void * t61 = gm_l0;
                        void * t62 = gm_l3;
                        uint32_t t63 = gm_l9;
                        uint64_t t64 = (uint64_t)t63;
                        uint32_t t65 = gm_l10;
                        uint64_t t66 = gm_f_st_rd_pllmvg8(t61, t62, t64, t65);
                        GM_ST(uint64_t, (((uint8_t *)t59) + (uintptr_t)t60 * 8), t66);
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t68 = (uint8_t)(t67 == ((uint8_t)2ULL));
                    if (!t68) {
                        goto gm_lb3;
                    }
                    memmove(((uint8_t *)&gm_l12), ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8), 24);
                    uint32_t t69 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                    uint64_t t70 = (uint64_t)t69;
                    gm_l13 = t70;
                    void * t71 = gm_l3;
                    uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 12));
                    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)t71) + (uintptr_t)t72 * 8));
                    gm_l14 = t73;
                    void * t74 = gm_l5;
                    uint64_t t75 = gm_l13;
                    uint8_t t76 = gm_f_in_store_irkskh4(t74, t75);
                    if (t76) {
                        void * t77 = gm_l0;
                        void * t78 = gm_l3;
                        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                        uint64_t t80 = (uint64_t)t79;
                        uint32_t t81 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 8));
                        uint64_t t82 = gm_l14;
                        gm_f_st_wr_lfidc38(t77, t78, t80, t81, t82);
                    } else {
                        memset(((uint8_t *)&gm_l15), 0, 8);
                        void * t83 = (void *)((uint8_t *)&gm_l15);
                        uint32_t t84 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 8));
                        uint64_t t85 = (uintptr_t)((uint64_t)0ULL);
                        uint64_t t86 = (uintptr_t)t84;
                        if (t85 > t86 || t86 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t85, t86, ((uint64_t)8ULL), gm_src7nelggmsos42, 232, 22);
                        uint64_t t87 = ((uintptr_t)t84) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t88;
                        GM_ST(void *, (uint8_t *)&t88, (void *)(((uint8_t *)t83 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(t87));
                        gm_l16 = t88;
                        void * t89 = gm_l0;
                        gm_b16_8 t90 = gm_l16;
                        uint64_t t91 = gm_l14;
                        gm_f_wr_word_npte9fs(t89, t90, t91);
                        void * t92 = gm_l0;
                        void * t93 = GM_LD(void *, (((uint8_t *)&gm_l12) + 16));
                        gm_tl874t2atnlh3 t94 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t93) + 72));
                        void * t95 = gm_l5;
                        uint32_t t96 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                        gm_b16_8 t97 = gm_l16;
                        gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
                        gm_f_set_local_ug1vgfu((void *)&gm_l41, (void *)NULL, cx, NULL, t92, t94, t95, t96, t98);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (t99) {
                        } else {
                            gm_t76123gfet73g t100 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l41) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t100);
                            goto gm_fdone;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)66ULL));
                    if (!t102) {
                        goto gm_lb4;
                    }
                    uint32_t t103 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l17 = t103;
                    uint32_t t104 = GM_LD(uint32_t, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 4));
                    gm_l18 = t104;
                    void * t105 = GM_LD(void *, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 8));
                    gm_l19 = t105;
                    void * t106 = gm_l3;
                    uint32_t t107 = gm_l17;
                    void * t108 = gm_l0;
                    void * t109 = gm_l19;
                    gm_tl874t2atnlh3 t110 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t109) + 72));
                    void * t111 = gm_l5;
                    uint32_t t112 = gm_l18;
                    gm_f_local_addr_o51qq3k((void *)&gm_l42, (void *)NULL, cx, NULL, t108, t110, t111, t112);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t113 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                    if (t113) {
                    } else {
                        gm_t76123gfet73g t114 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l42) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t114);
                        goto gm_fdone;
                    }
                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                    GM_ST(uint64_t, (((uint8_t *)t106) + (uintptr_t)t107 * 8), t115);
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)68ULL));
                    if (!t117) {
                        goto gm_lb5;
                    }
                    uint32_t t118 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l20 = t118;
                    void * t119 = gm_l3;
                    uint32_t t120 = gm_l20;
                    void * t121 = gm_l5;
                    uint64_t t122 = GM_LD(uint64_t, ((((uint8_t *)t121) + 136) + 8));
                    uint64_t t123 = (uint64_t)t122;
                    GM_ST(uint64_t, (((uint8_t *)t119) + (uintptr_t)t120 * 8), t123);
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t124 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t125 = (uint8_t)(t124 == ((uint8_t)44ULL));
                    if (!t125) {
                        goto gm_lb6;
                    }
                    uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l21 = t126;
                    void * t127 = GM_LD(void *, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 8));
                    gm_l22 = t127;
                    gm_tl874t2atnlh3 t128 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 16));
                    gm_l23 = t128;
                    void * t129 = gm_l5;
                    void * t130 = (void *)(((uint8_t *)t129) + 136);
                    uint8_t t131 = gm_l21;
                    void * t132 = gm_l22;
                    uint32_t t133 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
                    gm_tl874t2atnlh3 t134 = gm_l23;
                    gm_tlhuadprutvd6 t135;
                    GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t135 + 0), t131);
                    GM_ST(void *, ((uint8_t *)&t135 + 8), t132);
                    GM_ST(uint32_t, ((uint8_t *)&t135 + 16), t133);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t135 + 20), t134);
                    gm_b0_1 t136 = gm_f_push_afk8dfq_2((void *)NULL, cx, NULL, t130, &t135);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t138 = (uint8_t)(t137 == ((uint8_t)41ULL));
                    if (!t138) {
                        goto gm_lb7;
                    }
                    void * t139 = GM_LD(void *, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l24 = t139;
                    void * t140 = gm_l0;
                    void * t141 = gm_l1;
                    uint32_t t142 = GM_LD(uint32_t, (((uint8_t *)t141) + 8));
                    void * t143 = gm_l5;
                    void * t144 = gm_l3;
                    void * t145 = gm_l24;
                    gm_f_vm_gen_qp72g0e((void *)&gm_l43, (void *)NULL, cx, NULL, t140, t142, t143, t144, t145);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t146 = (uint8_t)!((((uint8_t *)&gm_l43))[0] != 0);
                    if (t146) {
                    } else {
                        gm_t76123gfet73g t147 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l43) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t147);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t148 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t149 = (uint8_t)(t148 == ((uint8_t)42ULL));
                    if (!t149) {
                        goto gm_lb8;
                    }
                    void * t150 = GM_LD(void *, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l25 = t150;
                    void * t151 = gm_l0;
                    gm_tbl8il92l97ut t152 = gm_l6;
                    void * t153 = gm_l3;
                    void * t154 = gm_l25;
                    gm_f_vm_exit_518ppgp((void *)&gm_l44, (void *)NULL, cx, NULL, t151, t152, t153, t154);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t155 = (uint8_t)!((((uint8_t *)&gm_l44))[0] != 0);
                    if (t155) {
                    } else {
                        gm_t76123gfet73g t156 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l44) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t156);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t157 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t158 = (uint8_t)(t157 == ((uint8_t)43ULL));
                    if (!t158) {
                        goto gm_lb9;
                    }
                    void * t159 = GM_LD(void *, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l26 = t159;
                    void * t160 = gm_l0;
                    gm_tbl8il92l97ut t161 = gm_l6;
                    void * t162 = gm_l3;
                    void * t163 = gm_l26;
                    gm_f_vm_with_on_t2rnhma((void *)&gm_l45, (void *)NULL, cx, NULL, t160, t161, t162, t163);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t164 = (uint8_t)!((((uint8_t *)&gm_l45))[0] != 0);
                    if (t164) {
                    } else {
                        gm_t76123gfet73g t165 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l45) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t165);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb9:;
                {
                    uint8_t t166 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t167 = (uint8_t)(t166 == ((uint8_t)69ULL));
                    if (!t167) {
                        goto gm_lb10;
                    }
                    uint32_t t168 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l27 = t168;
                    void * t169 = gm_l0;
                    gm_tbl8il92l97ut t170 = gm_l6;
                    void * t171 = gm_l3;
                    uint32_t t172 = gm_l27;
                    uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t171) + (uintptr_t)t172 * 8));
                    uint64_t t174 = gm_f_us_cuv01fp(t173);
                    gm_f_vm_unwind_vjclrtt((void *)&gm_l46, (void *)NULL, cx, NULL, t169, t170, t174, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t175 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                    if (t175) {
                    } else {
                        gm_t76123gfet73g t176 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l46) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t176);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)75ULL));
                    if (!t178) {
                        goto gm_lb11;
                    }
                    uint32_t t179 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l28 = t179;
                    void * t180 = gm_l3;
                    uint32_t t181 = gm_l28;
                    void * t182 = gm_l1;
                    uint32_t t183 = GM_LD(uint32_t, (((uint8_t *)t182) + 8));
                    uint64_t t184 = (uint64_t)t183;
                    GM_ST(uint64_t, (((uint8_t *)t180) + (uintptr_t)t181 * 8), t184);
                    goto gm_lb1;
                }
gm_lb11:;
            }
            {
                {
                    uint8_t t185 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t186 = (uint8_t)(t185 == ((uint8_t)76ULL));
                    if (!t186) {
                        goto gm_lb12;
                    }
                    uint32_t t187 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l29 = t187;
                    void * t188 = gm_l0;
                    void * t189 = gm_l1;
                    void * t190 = gm_l3;
                    uint32_t t191 = gm_l29;
                    gm_b0_1 t192 = gm_f_vm_cx_restore_2jns8vt((void *)NULL, cx, NULL, t188, t189, t190, t191);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t193 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t194 = (uint8_t)(t193 == ((uint8_t)78ULL));
                    if (!t194) {
                        goto gm_lb13;
                    }
                    memmove(((uint8_t *)&gm_l30), ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8), 32);
                    void * t195 = gm_l1;
                    void * t196 = gm_l0;
                    void * t197 = gm_l5;
                    void * t198 = gm_l1;
                    uint32_t t199 = GM_LD(uint32_t, (((uint8_t *)t198) + 8));
                    gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l30));
                    uint32_t t201 = GM_LD(uint32_t, (((uint8_t *)&gm_l30) + 16));
                    uint32_t t202 = GM_LD(uint32_t, (((uint8_t *)&gm_l30) + 20));
                    uint32_t t203 = GM_LD(uint32_t, (((uint8_t *)&gm_l30) + 24));
                    uint32_t t204 = gm_f_vm_with_decl_6uvg7c8((void *)NULL, cx, NULL, t196, t197, t199, t200, t201, t202, t203);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(uint32_t, (((uint8_t *)t195) + 8), t204);
                    goto gm_lb1;
                }
gm_lb13:;
                {
                    uint8_t t205 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t206 = (uint8_t)(t205 == ((uint8_t)79ULL));
                    if (!t206) {
                        goto gm_lb14;
                    }
                    uint32_t t207 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l31 = t207;
                    uint32_t t208 = GM_LD(uint32_t, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 4));
                    gm_l32 = t208;
                    void * t209 = gm_l3;
                    uint32_t t210 = gm_l31;
                    uint64_t t211 = (uint64_t)t210;
                    void * t212 = gm_f_fat_pnqciib(t209, t211);
                    void * t213 = gm_l0;
                    uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)t213) + 104));
                    uint64_t r215; bool o216 = __builtin_mul_overflow(((uint64_t)3ULL), t214, &r215);
                    if (o216) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 248, 45);
                    uint64_t t217 = r215;
                    uint64_t t218 = gm_f_us_cuv01fp(t217);
                    uint64_t t219 = ((uintptr_t)t218) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t220;
                    GM_ST(void *, (uint8_t *)&t220, (void *)(((uint8_t *)t212 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(t219));
                    gm_l33 = t220;
                    void * t221 = gm_l0;
                    gm_b16_8 t222 = gm_l33;
                    void * t223 = gm_l0;
                    uint32_t t224 = gm_l32;
                    uint64_t t225 = gm_f_fn_addr_odbbf6a(t223, t224);
                    gm_f_put_word_tfn443i(t221, t222, ((uint64_t)0ULL), t225);
                    void * t226 = gm_l0;
                    gm_b16_8 t227 = gm_l33;
                    void * t228 = gm_l0;
                    void * t229 = gm_l5;
                    uint32_t t230 = gm_f_frame_handle_k12gn88((void *)NULL, cx, NULL, t228, t229);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t231 = (uint64_t)t230;
                    gm_f_put_word_tfn443i(t226, t227, ((uint64_t)1ULL), t231);
                    void * t232 = gm_l0;
                    gm_b16_8 t233 = gm_l33;
                    uint32_t t234 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t235 = (uint64_t)t234;
                    gm_f_put_word_tfn443i(t232, t233, ((uint64_t)2ULL), t235);
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    uint8_t t236 = GM_LD(uint8_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 0));
                    uint8_t t237 = (uint8_t)(t236 == ((uint8_t)77ULL));
                    if (!t237) {
                        goto gm_lb15;
                    }
                    uint32_t t238 = GM_LD(uint32_t, ((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8));
                    gm_l34 = t238;
                    uint32_t t239 = GM_LD(uint32_t, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 4));
                    gm_l35 = t239;
                    uint32_t t240 = GM_LD(uint32_t, (((((uint8_t *)t23) + (uintptr_t)t24 * 56) + 8) + 8));
                    gm_l36 = t240;
                    {
                        uint32_t t241 = gm_l34;
                        void * t242 = gm_l5;
                        uint32_t t243 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
                        gm_tk20dunvmmkbp t244;
                        GM_ST(uint32_t, (uint8_t *)&t244 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t244 + 20, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t244 + 0), t241);
                        GM_ST(void *, ((uint8_t *)&t244 + 8), t242);
                        GM_ST(uint32_t, ((uint8_t *)&t244 + 16), t243);
                        GM_ST(uint8_t, (uint8_t *)&F.l37 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l37 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l37 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l37 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l37 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&F.l37 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tk20dunvmmkbp, ((uint8_t *)&F.l37 + 8), t244);
                    }
                    uint32_t t245 = gm_l35;
                    uint8_t t246 = (!(t245 == ((uint32_t)4294967295ULL)));
                    if (t246) {
                        uint32_t t247 = gm_l35;
                        uint64_t t248 = (uint64_t)t247;
                        gm_l38 = t248;
                        void * t249 = gm_l5;
                        void * t250 = GM_LD(void *, (((uint8_t *)t249) + 48));
                        uint64_t t251 = GM_LD(uint64_t, ((((uint8_t *)t249) + 48) + 8));
                        uint64_t t252 = gm_l38;
                        uint64_t t253 = gm_l38;
                        void * t254 = gm_l0;
                        uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)t254) + 104));
                        uint64_t r256; bool o257 = __builtin_mul_overflow(((uint64_t)2ULL), t255, &r256);
                        if (o257) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 257, 42);
                        uint64_t t258 = r256;
                        uint64_t t259 = gm_f_us_cuv01fp(t258);
                        uint64_t r260; bool o261 = __builtin_add_overflow(t253, t259, &r260);
                        if (o261) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 257, 35);
                        uint64_t t262 = r260;
                        uint64_t t263 = (uintptr_t)t252;
                        uint64_t t264 = (uintptr_t)t262;
                        if (t263 > t264 || t264 > (uintptr_t)t251) gm_trap_slice(t263, t264, t251, gm_src7nelggmsos42, 257, 23);
                        uint64_t t265 = ((uintptr_t)t262) - (uintptr_t)t252;
                        gm_b16_8 t266;
                        GM_ST(void *, (uint8_t *)&t266, (void *)(((uint8_t *)t250 + (uintptr_t)t252 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t266 + 8, (uintptr_t)(t265));
                        gm_l39 = t266;
                        {
                            uint32_t t267 = gm_l34;
                            void * t268 = gm_l0;
                            void * t269 = gm_l0;
                            gm_b16_8 t270 = gm_l39;
                            gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                            uint64_t t272 = gm_f_word_o2rcrhs(t269, t271, ((uint64_t)0ULL));
                            void * t273 = gm_f_frame_of_dgl92on(t268, t272);
                            void * t274 = gm_l0;
                            gm_b16_8 t275 = gm_l39;
                            gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                            uint64_t t277 = gm_f_word_o2rcrhs(t274, t276, ((uint64_t)1ULL));
                            if (!((uint64_t)(t277) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nelggmsos42, 258, 60);
                            uint32_t t278 = (uint32_t)t277;
                            gm_tk20dunvmmkbp t279;
                            GM_ST(uint32_t, (uint8_t *)&t279 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t279 + 20, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t279 + 0), t267);
                            GM_ST(void *, ((uint8_t *)&t279 + 8), t273);
                            GM_ST(uint32_t, ((uint8_t *)&t279 + 16), t278);
                            GM_ST(uint8_t, (uint8_t *)&F.l37 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l37 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l37 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l37 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l37 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l37 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tk20dunvmmkbp, ((uint8_t *)&F.l37 + 8), t279);
                        }
                    }
                    {
                        void * t280 = gm_l1;
                        void * t281 = gm_l0;
                        uint32_t t282 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 8));
                        void * t283 = gm_l0;
                        void * t284 = GM_LD(void *, ((uint8_t *)t283));
                        uint32_t t285 = gm_l34;
                        void * t286 = gm_f_handler_lit_bhej41i(t284, t285);
                        void * t287 = gm_l5;
                        uint64_t t288 = GM_LD(uint64_t, ((uint8_t *)t287));
                        uint32_t t289 = gm_l36;
                        void * t290 = gm_l5;
                        uint32_t t291 = gm_f_push_ctx_1rv0jgf((void *)NULL, cx, NULL, t281, t282, &(*(gm_tiilmfd16v3fc *)((uint8_t *)t286)), &(*(gm_tte9vgf6noic9 *)((uint8_t *)&F.l37)), t288, t289, t290);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint32_t, (((uint8_t *)t280) + 8), t291);
                    }
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    goto gm_lb1;
                }
gm_lb16:;
                gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 216, 5);
            }
        }
gm_lb1:;
    }
    {
        uint64_t t292 = gm_l4;
        uint64_t r293; bool o294 = __builtin_add_overflow(t292, ((uint64_t)1ULL), &r293);
        if (o294) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 264, 5);
        uint64_t t295 = r293;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t295);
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
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_free_3sul3fv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, uint64_t a4, gm_b16_8 a5) {
    struct gm_fr_vm_free_3sul3fv F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    void * gm_l2; /* code */
    void * gm_l3; /* regs */
    uint64_t gm_l4; /* pc */
    gm_b16_8 gm_l5; /* dst */
    uint32_t gm_l6; /* r */
    uint64_t gm_l7; /* v */
    uint8_t gm_l8; /* op */
    uint8_t gm_l9; /* signed */
    uint8_t gm_l10; /* wrap */
    uint32_t gm_l11; /* r */
    uint32_t gm_l12; /* ra */
    uint32_t gm_l13; /* rb */
    void * gm_l14; /* n */
    uint64_t gm_l15; /* p */
    uint64_t gm_l16; /* q */
    uint8_t gm_l17; /* op */
    uint8_t gm_l18; /* signed */
    uint8_t gm_l19; /* wrap */
    uint32_t gm_l20; /* bits */
    uint32_t gm_l21; /* r */
    uint32_t gm_l22; /* ra */
    uint32_t gm_l23; /* rb */
    void * gm_l24; /* n */
    uint64_t gm_l25; /* p */
    uint64_t gm_l26; /* q */
    uint32_t gm_l27; /* r */
    uint32_t gm_l28; /* at */
    uint32_t gm_l29; /* d */
    uint32_t gm_l30; /* size */
    uint32_t gm_l31; /* at */
    uint32_t gm_l32; /* d */
    uint32_t gm_l33; /* size */
    uint32_t gm_l34; /* v */
    uint32_t gm_l35; /* ri */
    uint32_t gm_l36; /* rl */
    void * gm_l37; /* n */
    uint64_t gm_l38; /* i */
    uint64_t gm_l39; /* len */
    uint8_t gm_l40; /* op */
    uint32_t gm_l41; /* r */
    uint32_t gm_l42; /* ra */
    uint32_t gm_l43; /* rb */
    uint64_t gm_l44; /* p */
    uint64_t gm_l45; /* q */
    gm_ttovhfee8mf28 gm_l46; /* t */
    gm_ttovhfee8mf28 gm_l47; /* shift */
    uint32_t gm_l48; /* r */
    uint32_t gm_l49; /* ra */
    uint32_t gm_l50; /* rb */
    void * gm_l51; /* n */
    uint64_t gm_l52; /* p */
    uint64_t gm_l53; /* q */
    gm_ttovhfee8mf28 gm_l54; /* t */
    gm_ttovhfee8mf28 gm_l55; /* shift */
    uint8_t gm_l56; /* wrap */
    uint32_t gm_l57; /* r */
    uint32_t gm_l58; /* ra */
    uint32_t gm_l59; /* rb */
    void * gm_l60; /* n */
    uint64_t gm_l61; /* p */
    uint64_t gm_l62; /* q */
    gm_ts6oqppjh0ba3 gm_l63; /* op */
    gm_tmn7n0n9raou5 gm_l64; /* how */
    uint32_t gm_l65; /* ra */
    uint32_t gm_l66; /* rb */
    uint32_t gm_l67; /* to */
    gm_tmn7n0n9raou5 gm_l68; /* how */
    uint8_t gm_l69; /* negated */
    uint32_t gm_l70; /* ra */
    uint32_t gm_l71; /* rb */
    uint32_t gm_l72; /* to */
    uint32_t gm_l74; /* r */
    uint32_t gm_l75; /* at */
    uint32_t gm_l76; /* size */
    uint32_t gm_l77; /* at */
    uint32_t gm_l78; /* size */
    uint32_t gm_l79; /* v */
    uint32_t gm_l80; /* r */
    uint32_t gm_l81; /* base */
    uint32_t gm_l82; /* off */
    uint32_t gm_l83; /* size */
    uint32_t gm_l84; /* align */
    void * gm_l85; /* n */
    uint64_t gm_l86; /* addr */
    gm_b16_8 gm_l88; /* b */
    gm_t04llc5uen0qo gm_l89; /* x */
    uint64_t gm_l90; /* addr */
    gm_b16_8 gm_l92; /* b */
    uint64_t gm_l94; /* i */
    uint64_t gm_l95; /* len */
    gm_b16_8 gm_l97; /* b */
    uint64_t gm_l99; /* i */
    uint64_t gm_l100; /* len */
    gm_b16_8 gm_l102; /* b */
    gm_b16_8 gm_l105; /* b */
    gm_b16_8 gm_l108; /* b */
    gm_t4h1llua034m2 gm_l109; /* x */
    uint64_t gm_l110; /* k */
    uint32_t gm_l111; /* r */
    uint64_t gm_l112; /* k */
    void * gm_l113; /* <tmp> */
    gm_ts6oqppjh0ba3 gm_l114; /* op */
    gm_tmn7n0n9raou5 gm_l115; /* how */
    uint32_t gm_l116; /* r */
    uint32_t gm_l117; /* ra */
    uint32_t gm_l118; /* rb */
    gm_tufm7evi61pnh gm_l119; /* x */
    uint32_t gm_l120; /* r */
    uint32_t gm_l121; /* x */
    gm_t4t5k7ie8q2ib gm_l123; /* x */
    gm_tsgq22mtkrem9 gm_l124; /* x */
    gm_tfd1kqjeh4les gm_l125; /* x */
    gm_to7n9gnqtgp47 gm_l126; /* x */
    uint32_t gm_l127; /* to */
    uint32_t gm_l128; /* r */
    uint32_t gm_l129; /* to */
    uint32_t gm_l130; /* r */
    uint32_t gm_l131; /* to */
    uint32_t gm_l132; /* r */
    uint32_t gm_l133; /* x */
    uint32_t gm_l134; /* to */
    uint64_t gm_l136; /* lo */
    uint64_t gm_l137; /* hi */
    uint64_t gm_l138; /* o */
    uint64_t gm_l139; /* pb */
    uint32_t gm_l140; /* at */
    gm_b16_8 gm_l141; /* b */
    GM_STACK_CHECK(&F, 6655u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint64_t gm_l142;
    gm_tf5srh4mp4b3i gm_l143;
    gm_t833u93mr4iob gm_l144;
    uint64_t gm_l145;
    gm_tf5srh4mp4b3i gm_l146;
    gm_t833u93mr4iob gm_l147;
    uint64_t gm_l148;
    uint64_t gm_l149;
    uint64_t gm_l150;
    gm_tf5srh4mp4b3i gm_l151;
    gm_t833u93mr4iob gm_l152;
    uint64_t gm_l153;
    gm_tf5srh4mp4b3i gm_l154;
    gm_t9qkh0rsooc8d gm_l155;
    gm_t833u93mr4iob gm_l156;
    gm_t833u93mr4iob gm_l157;
    gm_t934k1j7u70ct gm_l158;
    gm_t934k1j7u70ct gm_l159;
    gm_t934k1j7u70ct gm_l160;
    gm_t934k1j7u70ct gm_l161;
    gm_t934k1j7u70ct gm_l162;
    gm_t934k1j7u70ct gm_l163;
    uint64_t gm_l164;
    uint64_t gm_l165;
    uint64_t gm_l166;
    gm_t833u93mr4iob gm_l167;
    gm_tcfa6l7reoosn gm_l168;
    uint8_t gm_l169;
    uint8_t gm_l170;
    gm_tf5srh4mp4b3i gm_l171;
    {
        void * t41 = gm_l2;
        void * t42 = GM_LD(void *, ((uint8_t *)t41));
        uint64_t t43 = gm_l4;
        {
            {
                {
                    uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)0ULL));
                    if (!t45) {
                        goto gm_lb2;
                    }
                    uint32_t t46 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l6 = t46;
                    uint64_t t47 = GM_LD(uint64_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l7 = t47;
                    void * t48 = gm_l3;
                    uint32_t t49 = gm_l6;
                    uint64_t t50 = gm_l7;
                    GM_ST(uint64_t, (((uint8_t *)t48) + (uintptr_t)t49 * 8), t50);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t52 = (uint8_t)(t51 == ((uint8_t)21ULL));
                    if (!t52) {
                        goto gm_lb3;
                    }
                    uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l8 = t53;
                    uint8_t t54 = GM_LD(uint8_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 1));
                    gm_l9 = t54;
                    uint8_t t55 = GM_LD(uint8_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 2));
                    gm_l10 = t55;
                    uint32_t t56 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l11 = t56;
                    uint32_t t57 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l12 = t57;
                    uint32_t t58 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l13 = t58;
                    void * t59 = GM_LD(void *, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l14 = t59;
                    void * t60 = gm_l3;
                    uint32_t t61 = gm_l12;
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t60) + (uintptr_t)t61 * 8));
                    gm_l15 = t62;
                    void * t63 = gm_l3;
                    uint32_t t64 = gm_l13;
                    uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t63) + (uintptr_t)t64 * 8));
                    gm_l16 = t65;
                    void * t66 = gm_l3;
                    uint32_t t67 = gm_l11;
                    uint8_t t68 = gm_l8;
                    uint8_t t69 = gm_l9;
                    uint8_t t70 = gm_l10;
                    uint64_t t71 = gm_l15;
                    uint64_t t72 = gm_l16;
                    gm_tf5srh4mp4b3i t73 = gm_f_arith64_1qgkhf2(t68, t69, t70, t71, t72);
                    gm_l143 = t73;
                    uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l143))[8] != 0);
                    if (t74) {
                        uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l143));
                        gm_l142 = t75;
                    } else {
                        void * t76 = gm_l0;
                        uint8_t t77 = gm_l8;
                        gm_ts6oqppjh0ba3 t78 = gm_f_arith_op_90c7mvs(t77, ((uint8_t)0));
                        uint8_t t79 = gm_l9;
                        gm_ttovhfee8mf28 t80;
                        GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), t79);
                        GM_ST(uint32_t, ((uint8_t *)&t80 + 4), ((uint32_t)64ULL));
                        uint8_t t81 = gm_l9;
                        gm_ttovhfee8mf28 t82;
                        GM_ST(uint8_t, (uint8_t *)&t82 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t82 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), t81);
                        GM_ST(uint32_t, ((uint8_t *)&t82 + 4), ((uint32_t)64ULL));
                        uint64_t t83 = gm_l15;
                        uint64_t t84 = gm_l16;
                        void * t85 = gm_l14;
                        gm_f_int_word_ll0f7kf((void *)&gm_l144, (void *)NULL, cx, NULL, t76, t78, t80, t82, t83, t84, t85);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l144))[0] != 0);
                        if (t86) {
                        } else {
                            gm_t76123gfet73g t87 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l144) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t87);
                            goto gm_fdone;
                        }
                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l144) + 8));
                        gm_l142 = t88;
                    }
                    uint64_t t89 = gm_l142;
                    GM_ST(uint64_t, (((uint8_t *)t66) + (uintptr_t)t67 * 8), t89);
                    goto gm_lb1;
                }
gm_lb3:;
            }
            {
                {
                    uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)22ULL));
                    if (!t91) {
                        goto gm_lb4;
                    }
                    uint8_t t92 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l17 = t92;
                    uint8_t t93 = GM_LD(uint8_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 1));
                    gm_l18 = t93;
                    uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 2));
                    gm_l19 = t94;
                    uint32_t t95 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l20 = t95;
                    uint32_t t96 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l21 = t96;
                    uint32_t t97 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l22 = t97;
                    uint32_t t98 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l23 = t98;
                    void * t99 = GM_LD(void *, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 24));
                    gm_l24 = t99;
                    void * t100 = gm_l3;
                    uint32_t t101 = gm_l22;
                    uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)t100) + (uintptr_t)t101 * 8));
                    gm_l25 = t102;
                    void * t103 = gm_l3;
                    uint32_t t104 = gm_l23;
                    uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)t103) + (uintptr_t)t104 * 8));
                    gm_l26 = t105;
                    void * t106 = gm_l3;
                    uint32_t t107 = gm_l21;
                    uint8_t t108 = gm_l17;
                    uint8_t t109 = gm_l18;
                    uint8_t t110 = gm_l19;
                    uint32_t t111 = gm_l20;
                    uint64_t t112 = gm_l25;
                    uint64_t t113 = gm_l26;
                    gm_tf5srh4mp4b3i t114 = gm_f_arith32_nhlqegp(t108, t109, t110, t111, t112, t113);
                    gm_l146 = t114;
                    uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l146))[8] != 0);
                    if (t115) {
                        uint64_t t116 = GM_LD(uint64_t, ((uint8_t *)&gm_l146));
                        gm_l145 = t116;
                    } else {
                        void * t117 = gm_l0;
                        uint8_t t118 = gm_l17;
                        gm_ts6oqppjh0ba3 t119 = gm_f_arith_op_90c7mvs(t118, ((uint8_t)0));
                        uint8_t t120 = gm_l18;
                        uint32_t t121 = gm_l20;
                        gm_ttovhfee8mf28 t122;
                        GM_ST(uint8_t, (uint8_t *)&t122 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t122 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t122 + 0), t120);
                        GM_ST(uint32_t, ((uint8_t *)&t122 + 4), t121);
                        uint8_t t123 = gm_l18;
                        uint32_t t124 = gm_l20;
                        gm_ttovhfee8mf28 t125;
                        GM_ST(uint8_t, (uint8_t *)&t125 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t125 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t125 + 0), t123);
                        GM_ST(uint32_t, ((uint8_t *)&t125 + 4), t124);
                        uint64_t t126 = gm_l25;
                        uint64_t t127 = gm_l26;
                        void * t128 = gm_l24;
                        gm_f_int_word_ll0f7kf((void *)&gm_l147, (void *)NULL, cx, NULL, t117, t119, t122, t125, t126, t127, t128);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t129 = (uint8_t)!((((uint8_t *)&gm_l147))[0] != 0);
                        if (t129) {
                        } else {
                            gm_t76123gfet73g t130 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l147) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t130);
                            goto gm_fdone;
                        }
                        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l147) + 8));
                        gm_l145 = t131;
                    }
                    uint64_t t132 = gm_l145;
                    GM_ST(uint64_t, (((uint8_t *)t106) + (uintptr_t)t107 * 8), t132);
                    goto gm_lb1;
                }
gm_lb4:;
            }
            {
                {
                    uint8_t t133 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t134 = (uint8_t)(t133 == ((uint8_t)6ULL));
                    if (!t134) {
                        goto gm_lb5;
                    }
                    uint32_t t135 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l27 = t135;
                    uint32_t t136 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l28 = t136;
                    uint32_t t137 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l29 = t137;
                    uint32_t t138 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l30 = t138;
                    void * t139 = gm_l3;
                    uint32_t t140 = gm_l27;
                    void * t141 = gm_l0;
                    void * t142 = gm_l3;
                    uint32_t t143 = gm_l28;
                    uint64_t t144 = (uint64_t)t143;
                    void * t145 = gm_l3;
                    uint32_t t146 = gm_l29;
                    uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)t145) + (uintptr_t)t146 * 8));
                    uint64_t t148 = gm_f_us_cuv01fp(t147);
                    uint64_t r149; bool o150 = __builtin_add_overflow(t144, t148, &r149);
                    if (o150) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 20, 65);
                    uint64_t t151 = r149;
                    uint32_t t152 = gm_l30;
                    uint64_t t153 = gm_f_st_rd_pllmvg8(t141, t142, t151, t152);
                    GM_ST(uint64_t, (((uint8_t *)t139) + (uintptr_t)t140 * 8), t153);
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t154 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t155 = (uint8_t)(t154 == ((uint8_t)7ULL));
                    if (!t155) {
                        goto gm_lb6;
                    }
                    uint32_t t156 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l31 = t156;
                    uint32_t t157 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l32 = t157;
                    uint32_t t158 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l33 = t158;
                    uint32_t t159 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l34 = t159;
                    void * t160 = gm_l0;
                    void * t161 = gm_l3;
                    uint32_t t162 = gm_l31;
                    uint64_t t163 = (uint64_t)t162;
                    void * t164 = gm_l3;
                    uint32_t t165 = gm_l32;
                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)t164) + (uintptr_t)t165 * 8));
                    uint64_t t167 = gm_f_us_cuv01fp(t166);
                    uint64_t r168; bool o169 = __builtin_add_overflow(t163, t167, &r168);
                    if (o169) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 21, 56);
                    uint64_t t170 = r168;
                    uint32_t t171 = gm_l33;
                    void * t172 = gm_l3;
                    uint32_t t173 = gm_l34;
                    uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)t172) + (uintptr_t)t173 * 8));
                    gm_f_st_wr_lfidc38(t160, t161, t170, t171, t174);
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t175 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t176 = (uint8_t)(t175 == ((uint8_t)23ULL));
                    if (!t176) {
                        goto gm_lb7;
                    }
                    uint32_t t177 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l35 = t177;
                    uint32_t t178 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l36 = t178;
                    void * t179 = GM_LD(void *, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l37 = t179;
                    void * t180 = gm_l3;
                    uint32_t t181 = gm_l35;
                    uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t180) + (uintptr_t)t181 * 8));
                    gm_l38 = t182;
                    void * t183 = gm_l3;
                    uint32_t t184 = gm_l36;
                    uint64_t t185 = GM_LD(uint64_t, (((uint8_t *)t183) + (uintptr_t)t184 * 8));
                    gm_l39 = t185;
                    uint64_t t186 = gm_l38;
                    uint64_t t187 = gm_l39;
                    uint8_t t188 = (t186 >= t187);
                    if (t188) {
                        void * t189 = gm_l0;
                        void * t190 = gm_l37;
                        uint64_t t191 = gm_l38;
                        uint64_t t192 = gm_l39;
                        gm_t76123gfet73g t193;
                        gm_f_bounds_trap_8kujpqq((void *)&t193, (void *)NULL, cx, NULL, t189, t190, t191, t192);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t193);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t194 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)8ULL));
                    if (!t195) {
                        goto gm_lb8;
                    }
                    uint8_t t196 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l40 = t196;
                    uint32_t t197 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l41 = t197;
                    uint32_t t198 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l42 = t198;
                    uint32_t t199 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l43 = t199;
                    void * t200 = gm_l3;
                    uint32_t t201 = gm_l42;
                    uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)t200) + (uintptr_t)t201 * 8));
                    gm_l44 = t202;
                    void * t203 = gm_l3;
                    uint32_t t204 = gm_l43;
                    uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t203) + (uintptr_t)t204 * 8));
                    gm_l45 = t205;
                    void * t206 = gm_l3;
                    uint32_t t207 = gm_l41;
                    uint8_t t208 = gm_l40;
                    uint8_t t209 = ((t208 == ((uint8_t)0ULL)));
                    if (t209) {
                        uint64_t t210 = gm_l44;
                        uint64_t t211 = gm_l45;
                        uint64_t t212 = (uint64_t)(t210 & t211);
                        gm_l148 = t212;
                    } else {
                        uint8_t t213 = gm_l40;
                        uint8_t t214 = ((t213 == ((uint8_t)1ULL)));
                        if (t214) {
                            uint64_t t215 = gm_l44;
                            uint64_t t216 = gm_l45;
                            uint64_t t217 = (uint64_t)(t215 | t216);
                            gm_l149 = t217;
                        } else {
                            uint64_t t218 = gm_l44;
                            uint64_t t219 = gm_l45;
                            uint64_t t220 = (uint64_t)(t218 ^ t219);
                            gm_l149 = t220;
                        }
                        uint64_t t221 = gm_l149;
                        gm_l148 = t221;
                    }
                    uint64_t t222 = gm_l148;
                    GM_ST(uint64_t, (((uint8_t *)t206) + (uintptr_t)t207 * 8), t222);
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t223 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t224 = (uint8_t)(t223 == ((uint8_t)9ULL));
                    if (!t224) {
                        goto gm_lb9;
                    }
                    gm_ttovhfee8mf28 t225 = GM_LD(gm_ttovhfee8mf28, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l46 = t225;
                    gm_ttovhfee8mf28 t226 = GM_LD(gm_ttovhfee8mf28, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l47 = t226;
                    uint32_t t227 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l48 = t227;
                    uint32_t t228 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 20));
                    gm_l49 = t228;
                    uint32_t t229 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 24));
                    gm_l50 = t229;
                    void * t230 = GM_LD(void *, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 32));
                    gm_l51 = t230;
                    void * t231 = gm_l3;
                    uint32_t t232 = gm_l49;
                    uint64_t t233 = GM_LD(uint64_t, (((uint8_t *)t231) + (uintptr_t)t232 * 8));
                    gm_l52 = t233;
                    void * t234 = gm_l3;
                    uint32_t t235 = gm_l50;
                    uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)t234) + (uintptr_t)t235 * 8));
                    gm_l53 = t236;
                    void * t237 = gm_l3;
                    uint32_t t238 = gm_l48;
                    gm_ttovhfee8mf28 t239 = gm_l46;
                    gm_ttovhfee8mf28 t240 = gm_l47;
                    uint64_t t241 = gm_l52;
                    uint64_t t242 = gm_l53;
                    gm_tf5srh4mp4b3i t243 = gm_f_shr_fast_a85963d(GM_CONV(gm_csfd6et11lk21p, t239), GM_CONV(gm_csfd6et11lk21p, t240), t241, t242);
                    gm_l151 = t243;
                    uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l151))[8] != 0);
                    if (t244) {
                        uint64_t t245 = GM_LD(uint64_t, ((uint8_t *)&gm_l151));
                        gm_l150 = t245;
                    } else {
                        void * t246 = gm_l0;
                        gm_ttovhfee8mf28 t247 = gm_l46;
                        gm_ttovhfee8mf28 t248 = gm_l47;
                        uint64_t t249 = gm_l52;
                        uint64_t t250 = gm_l53;
                        void * t251 = gm_l51;
                        gm_ts6oqppjh0ba3 t252;
                        GM_ST(uint8_t, (uint8_t *)&t252 + 1, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t252 + 0), ((uint8_t)6ULL));
                        gm_f_int_word_ll0f7kf((void *)&gm_l152, (void *)NULL, cx, NULL, t246, t252, t247, t248, t249, t250, t251);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l152))[0] != 0);
                        if (t253) {
                        } else {
                            gm_t76123gfet73g t254 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l152) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t254);
                            goto gm_fdone;
                        }
                        uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l152) + 8));
                        gm_l150 = t255;
                    }
                    uint64_t t256 = gm_l150;
                    GM_ST(uint64_t, (((uint8_t *)t237) + (uintptr_t)t238 * 8), t256);
                    goto gm_lb1;
                }
gm_lb9:;
            }
            {
                {
                    uint8_t t257 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t258 = (uint8_t)(t257 == ((uint8_t)10ULL));
                    if (!t258) {
                        goto gm_lb10;
                    }
                    gm_ttovhfee8mf28 t259 = GM_LD(gm_ttovhfee8mf28, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l54 = t259;
                    gm_ttovhfee8mf28 t260 = GM_LD(gm_ttovhfee8mf28, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l55 = t260;
                    uint8_t t261 = GM_LD(uint8_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l56 = t261;
                    uint32_t t262 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 20));
                    gm_l57 = t262;
                    uint32_t t263 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 24));
                    gm_l58 = t263;
                    uint32_t t264 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 28));
                    gm_l59 = t264;
                    void * t265 = GM_LD(void *, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 32));
                    gm_l60 = t265;
                    void * t266 = gm_l3;
                    uint32_t t267 = gm_l58;
                    uint64_t t268 = GM_LD(uint64_t, (((uint8_t *)t266) + (uintptr_t)t267 * 8));
                    gm_l61 = t268;
                    void * t269 = gm_l3;
                    uint32_t t270 = gm_l59;
                    uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)t269) + (uintptr_t)t270 * 8));
                    gm_l62 = t271;
                    void * t272 = gm_l3;
                    uint32_t t273 = gm_l57;
                    gm_ttovhfee8mf28 t274 = gm_l54;
                    gm_ttovhfee8mf28 t275 = gm_l55;
                    uint8_t t276 = gm_l56;
                    uint64_t t277 = gm_l61;
                    uint64_t t278 = gm_l62;
                    gm_tf5srh4mp4b3i t279 = gm_f_shl_fast_t4v008q(GM_CONV(gm_csfd6et11lk21p, t274), GM_CONV(gm_csfd6et11lk21p, t275), t276, t277, t278);
                    gm_l154 = t279;
                    uint8_t t280 = (uint8_t)((((uint8_t *)&gm_l154))[8] != 0);
                    if (t280) {
                        uint64_t t281 = GM_LD(uint64_t, ((uint8_t *)&gm_l154));
                        gm_l153 = t281;
                    } else {
                        void * t282 = gm_l0;
                        uint8_t t283 = gm_l56;
                        if (t283) {
                            gm_t9qkh0rsooc8d t284;
                            GM_ST(uint8_t, ((uint8_t *)&t284 + 0), ((uint8_t)1ULL));
                            gm_l155 = t284;
                        } else {
                            gm_t9qkh0rsooc8d t285;
                            GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)0ULL));
                            gm_l155 = t285;
                        }
                        gm_t9qkh0rsooc8d t286 = gm_l155;
                        gm_ttovhfee8mf28 t287 = gm_l54;
                        gm_ttovhfee8mf28 t288 = gm_l55;
                        uint64_t t289 = gm_l61;
                        uint64_t t290 = gm_l62;
                        void * t291 = gm_l60;
                        gm_ts6oqppjh0ba3 t292;
                        GM_ST(uint8_t, ((uint8_t *)&t292 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t292 + 1), t286);
                        gm_f_int_word_ll0f7kf((void *)&gm_l156, (void *)NULL, cx, NULL, t282, t292, t287, t288, t289, t290, t291);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t293 = (uint8_t)!((((uint8_t *)&gm_l156))[0] != 0);
                        if (t293) {
                        } else {
                            gm_t76123gfet73g t294 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l156) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t294);
                            goto gm_fdone;
                        }
                        uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l156) + 8));
                        gm_l153 = t295;
                    }
                    uint64_t t296 = gm_l153;
                    GM_ST(uint64_t, (((uint8_t *)t272) + (uintptr_t)t273 * 8), t296);
                    goto gm_lb1;
                }
gm_lb10:;
            }
            {
                {
                    uint8_t t297 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t298 = (uint8_t)(t297 == ((uint8_t)24ULL));
                    if (!t298) {
                        goto gm_lb11;
                    }
                    gm_ts6oqppjh0ba3 t299 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l63 = t299;
                    gm_tmn7n0n9raou5 t300 = GM_LD(gm_tmn7n0n9raou5, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l64 = t300;
                    uint32_t t301 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l65 = t301;
                    uint32_t t302 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l66 = t302;
                    uint32_t t303 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 20));
                    gm_l67 = t303;
                    gm_ts6oqppjh0ba3 t304 = gm_l63;
                    gm_tmn7n0n9raou5 t305 = gm_l64;
                    void * t306 = gm_l3;
                    uint32_t t307 = gm_l65;
                    uint64_t t308 = GM_LD(uint64_t, (((uint8_t *)t306) + (uintptr_t)t307 * 8));
                    void * t309 = gm_l3;
                    uint32_t t310 = gm_l66;
                    uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)t309) + (uintptr_t)t310 * 8));
                    uint8_t t312 = gm_f_word_less_l13biee(t304, t305, t308, t311);
                    uint8_t t313 = (uint8_t)!t312;
                    if (t313) {
                        uint32_t t314 = gm_l67;
                        uint64_t t315 = (uint64_t)t314;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t315);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t316 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t317 = (uint8_t)(t316 == ((uint8_t)25ULL));
                    if (!t317) {
                        goto gm_lb12;
                    }
                    gm_tmn7n0n9raou5 t318 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l68 = t318;
                    uint8_t t319 = GM_LD(uint8_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l69 = t319;
                    uint32_t t320 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l70 = t320;
                    uint32_t t321 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l71 = t321;
                    uint32_t t322 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 20));
                    gm_l72 = t322;
                    gm_tmn7n0n9raou5 t323 = gm_l68;
                    void * t324 = gm_l3;
                    uint32_t t325 = gm_l70;
                    uint64_t t326 = GM_LD(uint64_t, (((uint8_t *)t324) + (uintptr_t)t325 * 8));
                    void * t327 = gm_l3;
                    uint32_t t328 = gm_l71;
                    uint64_t t329 = GM_LD(uint64_t, (((uint8_t *)t327) + (uintptr_t)t328 * 8));
                    uint8_t t330 = gm_f_word_eq_8jc0uot(t323, t326, t329);
                    uint8_t t331 = gm_l69;
                    uint8_t t332 = ((t330 == t331));
                    if (t332) {
                        uint32_t t333 = gm_l72;
                        uint64_t t334 = (uint64_t)t333;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t334);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t335 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t336 = (uint8_t)(t335 == ((uint8_t)20ULL));
                    if (!t336) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&F.l73), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 40);
                    }
                    {
                        void * t337 = gm_l3;
                        uint32_t t338 = GM_LD(uint32_t, (((uint8_t *)&F.l73) + 20));
                        void * t339 = gm_l0;
                        gm_ts6oqppjh0ba3 t340 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&F.l73));
                        gm_ttovhfee8mf28 t341 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&F.l73) + 4));
                        gm_ttovhfee8mf28 t342 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&F.l73) + 12));
                        void * t343 = gm_l3;
                        uint32_t t344 = GM_LD(uint32_t, (((uint8_t *)&F.l73) + 24));
                        uint64_t t345 = GM_LD(uint64_t, (((uint8_t *)t343) + (uintptr_t)t344 * 8));
                        void * t346 = gm_l3;
                        uint32_t t347 = GM_LD(uint32_t, (((uint8_t *)&F.l73) + 28));
                        uint64_t t348 = GM_LD(uint64_t, (((uint8_t *)t346) + (uintptr_t)t347 * 8));
                        void * t349 = GM_LD(void *, (((uint8_t *)&F.l73) + 32));
                        gm_f_int_word_ll0f7kf((void *)&gm_l157, (void *)NULL, cx, NULL, t339, t340, t341, t342, t345, t348, t349);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t350 = (uint8_t)!((((uint8_t *)&gm_l157))[0] != 0);
                        if (t350) {
                        } else {
                            gm_t76123gfet73g t351 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l157) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t351);
                            goto gm_fdone;
                        }
                        uint64_t t352 = GM_LD(uint64_t, (((uint8_t *)&gm_l157) + 8));
                        GM_ST(uint64_t, (((uint8_t *)t337) + (uintptr_t)t338 * 8), t352);
                    }
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    uint8_t t353 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t354 = (uint8_t)(t353 == ((uint8_t)3ULL));
                    if (!t354) {
                        goto gm_lb14;
                    }
                    uint32_t t355 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l74 = t355;
                    uint32_t t356 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l75 = t356;
                    uint32_t t357 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l76 = t357;
                    void * t358 = gm_l3;
                    uint32_t t359 = gm_l74;
                    void * t360 = gm_l0;
                    void * t361 = gm_l3;
                    uint32_t t362 = gm_l75;
                    uint64_t t363 = (uint64_t)t362;
                    uint32_t t364 = gm_l76;
                    uint64_t t365 = gm_f_st_rd_pllmvg8(t360, t361, t363, t364);
                    GM_ST(uint64_t, (((uint8_t *)t358) + (uintptr_t)t359 * 8), t365);
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t366 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t367 = (uint8_t)(t366 == ((uint8_t)4ULL));
                    if (!t367) {
                        goto gm_lb15;
                    }
                    uint32_t t368 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l77 = t368;
                    uint32_t t369 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l78 = t369;
                    uint32_t t370 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l79 = t370;
                    void * t371 = gm_l0;
                    void * t372 = gm_l3;
                    uint32_t t373 = gm_l77;
                    uint64_t t374 = (uint64_t)t373;
                    uint32_t t375 = gm_l78;
                    void * t376 = gm_l3;
                    uint32_t t377 = gm_l79;
                    uint64_t t378 = GM_LD(uint64_t, (((uint8_t *)t376) + (uintptr_t)t377 * 8));
                    gm_f_st_wr_lfidc38(t371, t372, t374, t375, t378);
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t379 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t380 = (uint8_t)(t379 == ((uint8_t)12ULL));
                    if (!t380) {
                        goto gm_lb16;
                    }
                    uint32_t t381 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l80 = t381;
                    uint32_t t382 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l81 = t382;
                    uint32_t t383 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l82 = t383;
                    uint32_t t384 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l83 = t384;
                    uint32_t t385 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l84 = t385;
                    void * t386 = GM_LD(void *, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 24));
                    gm_l85 = t386;
                    void * t387 = gm_l3;
                    uint32_t t388 = gm_l81;
                    uint64_t t389 = GM_LD(uint64_t, (((uint8_t *)t387) + (uintptr_t)t388 * 8));
                    uint32_t t390 = gm_l82;
                    uint64_t t391 = (uint64_t)t390;
                    uint64_t t392 = (uint64_t)((uint64_t)t389 + (uint64_t)t391);
                    gm_l86 = t392;
                    void * t393 = gm_l0;
                    void * t394 = (void *)(((uint8_t *)t393) + 112);
                    uint64_t t395 = gm_l86;
                    uint32_t t396 = gm_l83;
                    uint64_t t397 = (uint64_t)t396;
                    uint32_t t398 = gm_l84;
                    uint64_t t399 = (uint64_t)t398;
                    gm_f_read_u6r4vns((void *)&gm_l158, t394, t395, t397, t399);
                    uint8_t t400 = (uint8_t)!((((uint8_t *)&gm_l158))[0] != 0);
                    if (t400) {
                        gm_b16_8 t401 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l158) + 8));
                        gm_l88 = t401;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l87), (((uint8_t *)&gm_l158) + 8), 40);
                        }
                        {
                            void * t402 = gm_l0;
                            void * t403 = gm_l85;
                            gm_tl874t2atnlh3 t404 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t403) + 72));
                            gm_t76123gfet73g t405;
                            gm_f_mem_trap_ecogko0((void *)&t405, (void *)NULL, cx, NULL, t402, t404, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l87)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t405);
                            goto gm_fdone;
                        }
                    }
                    void * t406 = gm_l3;
                    uint32_t t407 = gm_l80;
                    void * t408 = gm_l0;
                    gm_b16_8 t409 = gm_l88;
                    gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&t409));
                    uint64_t t411 = gm_f_rd_word_8flcq6o(t408, t410);
                    GM_ST(uint64_t, (((uint8_t *)t406) + (uintptr_t)t407 * 8), t411);
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t412 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t413 = (uint8_t)(t412 == ((uint8_t)13ULL));
                    if (!t413) {
                        goto gm_lb17;
                    }
                    {
                        memmove(((uint8_t *)&gm_l89), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 32);
                    }
                    void * t414 = gm_l3;
                    uint32_t t415 = GM_LD(uint32_t, ((uint8_t *)&gm_l89));
                    uint64_t t416 = GM_LD(uint64_t, (((uint8_t *)t414) + (uintptr_t)t415 * 8));
                    uint32_t t417 = GM_LD(uint32_t, (((uint8_t *)&gm_l89) + 4));
                    uint64_t t418 = (uint64_t)t417;
                    uint64_t t419 = (uint64_t)((uint64_t)t416 + (uint64_t)t418);
                    gm_l90 = t419;
                    {
                        void * t420 = gm_l0;
                        void * t421 = (void *)(((uint8_t *)t420) + 112);
                        uint64_t t422 = gm_l90;
                        uint32_t t423 = GM_LD(uint32_t, (((uint8_t *)&gm_l89) + 8));
                        uint64_t t424 = (uint64_t)t423;
                        uint32_t t425 = GM_LD(uint32_t, (((uint8_t *)&gm_l89) + 12));
                        uint64_t t426 = (uint64_t)t425;
                        gm_f_write_view_pebit6h((void *)&gm_l159, t421, t422, t424, t426);
                    }
                    uint8_t t427 = (uint8_t)!((((uint8_t *)&gm_l159))[0] != 0);
                    if (t427) {
                        gm_b16_8 t428 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l159) + 8));
                        gm_l92 = t428;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l91), (((uint8_t *)&gm_l159) + 8), 40);
                        }
                        {
                            void * t429 = gm_l0;
                            void * t430 = GM_LD(void *, (((uint8_t *)&gm_l89) + 24));
                            gm_tl874t2atnlh3 t431 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t430) + 72));
                            gm_t76123gfet73g t432;
                            gm_f_mem_trap_ecogko0((void *)&t432, (void *)NULL, cx, NULL, t429, t431, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l91)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t432);
                            goto gm_fdone;
                        }
                    }
                    void * t433 = gm_l0;
                    gm_b16_8 t434 = gm_l92;
                    void * t435 = gm_l3;
                    uint32_t t436 = GM_LD(uint32_t, (((uint8_t *)&gm_l89) + 16));
                    uint64_t t437 = GM_LD(uint64_t, (((uint8_t *)t435) + (uintptr_t)t436 * 8));
                    gm_f_wr_word_npte9fs(t433, t434, t437);
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t438 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t439 = (uint8_t)(t438 == ((uint8_t)14ULL));
                    if (!t439) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&F.l93), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 40);
                    }
                    void * t440 = gm_l3;
                    uint32_t t441 = GM_LD(uint32_t, (((uint8_t *)&F.l93) + 12));
                    uint64_t t442 = GM_LD(uint64_t, (((uint8_t *)t440) + (uintptr_t)t441 * 8));
                    gm_l94 = t442;
                    void * t443 = gm_l3;
                    uint32_t t444 = GM_LD(uint32_t, (((uint8_t *)&F.l93) + 8));
                    uint64_t t445 = GM_LD(uint64_t, (((uint8_t *)t443) + (uintptr_t)t444 * 8));
                    gm_l95 = t445;
                    uint64_t t446 = gm_l94;
                    uint64_t t447 = gm_l95;
                    uint8_t t448 = (t446 >= t447);
                    if (t448) {
                        void * t449 = gm_l0;
                        void * t450 = GM_LD(void *, (((uint8_t *)&F.l93) + 32));
                        uint64_t t451 = gm_l94;
                        uint64_t t452 = gm_l95;
                        gm_t76123gfet73g t453;
                        gm_f_bounds_trap_8kujpqq((void *)&t453, (void *)NULL, cx, NULL, t449, t450, t451, t452);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t453);
                        goto gm_fdone;
                    }
                    {
                        void * t454 = gm_l0;
                        void * t455 = (void *)(((uint8_t *)t454) + 112);
                        void * t456 = gm_l3;
                        uint32_t t457 = GM_LD(uint32_t, (((uint8_t *)&F.l93) + 4));
                        uint64_t t458 = GM_LD(uint64_t, (((uint8_t *)t456) + (uintptr_t)t457 * 8));
                        uint64_t t459 = gm_l94;
                        uint64_t t460 = GM_LD(uint64_t, (((uint8_t *)&F.l93) + 16));
                        uint64_t r461; bool o462 = __builtin_mul_overflow(t459, t460, &r461);
                        if (o462) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 61, 42);
                        uint64_t t463 = r461;
                        uint64_t t464 = (uint64_t)((uint64_t)t458 + (uint64_t)t463);
                        uint32_t t465 = GM_LD(uint32_t, (((uint8_t *)&F.l93) + 24));
                        uint64_t t466 = (uint64_t)t465;
                        uint32_t t467 = GM_LD(uint32_t, (((uint8_t *)&F.l93) + 28));
                        uint64_t t468 = (uint64_t)t467;
                        gm_f_read_u6r4vns((void *)&gm_l160, t455, t464, t466, t468);
                    }
                    uint8_t t469 = (uint8_t)!((((uint8_t *)&gm_l160))[0] != 0);
                    if (t469) {
                        gm_b16_8 t470 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l160) + 8));
                        gm_l97 = t470;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l96), (((uint8_t *)&gm_l160) + 8), 40);
                        }
                        {
                            void * t471 = gm_l0;
                            void * t472 = GM_LD(void *, (((uint8_t *)&F.l93) + 32));
                            gm_tl874t2atnlh3 t473 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t472) + 72));
                            gm_t76123gfet73g t474;
                            gm_f_mem_trap_ecogko0((void *)&t474, (void *)NULL, cx, NULL, t471, t473, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l96)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t474);
                            goto gm_fdone;
                        }
                    }
                    void * t475 = gm_l3;
                    uint32_t t476 = GM_LD(uint32_t, ((uint8_t *)&F.l93));
                    void * t477 = gm_l0;
                    gm_b16_8 t478 = gm_l97;
                    gm_b16_8 t479 = GM_LD(gm_b16_8, ((uint8_t *)&t478));
                    uint64_t t480 = gm_f_rd_word_8flcq6o(t477, t479);
                    GM_ST(uint64_t, (((uint8_t *)t475) + (uintptr_t)t476 * 8), t480);
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t481 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t482 = (uint8_t)(t481 == ((uint8_t)15ULL));
                    if (!t482) {
                        goto gm_lb19;
                    }
                    {
                        memmove(((uint8_t *)&F.l98), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 48);
                    }
                    void * t483 = gm_l3;
                    uint32_t t484 = GM_LD(uint32_t, (((uint8_t *)&F.l98) + 8));
                    uint64_t t485 = GM_LD(uint64_t, (((uint8_t *)t483) + (uintptr_t)t484 * 8));
                    gm_l99 = t485;
                    void * t486 = gm_l3;
                    uint32_t t487 = GM_LD(uint32_t, (((uint8_t *)&F.l98) + 4));
                    uint64_t t488 = GM_LD(uint64_t, (((uint8_t *)t486) + (uintptr_t)t487 * 8));
                    gm_l100 = t488;
                    uint64_t t489 = gm_l99;
                    uint64_t t490 = gm_l100;
                    uint8_t t491 = (t489 >= t490);
                    if (t491) {
                        void * t492 = gm_l0;
                        void * t493 = GM_LD(void *, (((uint8_t *)&F.l98) + 40));
                        uint64_t t494 = gm_l99;
                        uint64_t t495 = gm_l100;
                        gm_t76123gfet73g t496;
                        gm_f_bounds_trap_8kujpqq((void *)&t496, (void *)NULL, cx, NULL, t492, t493, t494, t495);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t496);
                        goto gm_fdone;
                    }
                    {
                        void * t497 = gm_l0;
                        void * t498 = (void *)(((uint8_t *)t497) + 112);
                        void * t499 = gm_l3;
                        uint32_t t500 = GM_LD(uint32_t, ((uint8_t *)&F.l98));
                        uint64_t t501 = GM_LD(uint64_t, (((uint8_t *)t499) + (uintptr_t)t500 * 8));
                        uint64_t t502 = gm_l99;
                        uint64_t t503 = GM_LD(uint64_t, (((uint8_t *)&F.l98) + 16));
                        uint64_t r504; bool o505 = __builtin_mul_overflow(t502, t503, &r504);
                        if (o505) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 68, 48);
                        uint64_t t506 = r504;
                        uint64_t t507 = (uint64_t)((uint64_t)t501 + (uint64_t)t506);
                        uint32_t t508 = GM_LD(uint32_t, (((uint8_t *)&F.l98) + 24));
                        uint64_t t509 = (uint64_t)t508;
                        uint32_t t510 = GM_LD(uint32_t, (((uint8_t *)&F.l98) + 28));
                        uint64_t t511 = (uint64_t)t510;
                        gm_f_write_view_pebit6h((void *)&gm_l161, t498, t507, t509, t511);
                    }
                    uint8_t t512 = (uint8_t)!((((uint8_t *)&gm_l161))[0] != 0);
                    if (t512) {
                        gm_b16_8 t513 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l161) + 8));
                        gm_l102 = t513;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l101), (((uint8_t *)&gm_l161) + 8), 40);
                        }
                        {
                            void * t514 = gm_l0;
                            void * t515 = GM_LD(void *, (((uint8_t *)&F.l98) + 40));
                            gm_tl874t2atnlh3 t516 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t515) + 72));
                            gm_t76123gfet73g t517;
                            gm_f_mem_trap_ecogko0((void *)&t517, (void *)NULL, cx, NULL, t514, t516, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l101)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t517);
                            goto gm_fdone;
                        }
                    }
                    void * t518 = gm_l0;
                    gm_b16_8 t519 = gm_l102;
                    void * t520 = gm_l3;
                    uint32_t t521 = GM_LD(uint32_t, (((uint8_t *)&F.l98) + 32));
                    uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t520) + (uintptr_t)t521 * 8));
                    gm_f_wr_word_npte9fs(t518, t519, t522);
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t523 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t524 = (uint8_t)(t523 == ((uint8_t)16ULL));
                    if (!t524) {
                        goto gm_lb20;
                    }
                    {
                        memmove(((uint8_t *)&F.l103), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 40);
                    }
                    {
                        void * t525 = gm_l0;
                        void * t526 = (void *)(((uint8_t *)t525) + 112);
                        void * t527 = gm_l3;
                        uint32_t t528 = GM_LD(uint32_t, (((uint8_t *)&F.l103) + 4));
                        uint64_t t529 = GM_LD(uint64_t, (((uint8_t *)t527) + (uintptr_t)t528 * 8));
                        void * t530 = gm_l3;
                        uint32_t t531 = GM_LD(uint32_t, (((uint8_t *)&F.l103) + 8));
                        uint64_t t532 = GM_LD(uint64_t, (((uint8_t *)t530) + (uintptr_t)t531 * 8));
                        uint64_t t533 = GM_LD(uint64_t, (((uint8_t *)&F.l103) + 16));
                        uint64_t t534 = (uint64_t)((uint64_t)t532 * (uint64_t)t533);
                        uint64_t t535 = (uint64_t)((uint64_t)t529 + (uint64_t)t534);
                        uint32_t t536 = GM_LD(uint32_t, (((uint8_t *)&F.l103) + 24));
                        uint64_t t537 = (uint64_t)t536;
                        uint32_t t538 = GM_LD(uint32_t, (((uint8_t *)&F.l103) + 28));
                        uint64_t t539 = (uint64_t)t538;
                        gm_f_read_u6r4vns((void *)&gm_l162, t526, t535, t537, t539);
                    }
                    uint8_t t540 = (uint8_t)!((((uint8_t *)&gm_l162))[0] != 0);
                    if (t540) {
                        gm_b16_8 t541 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l162) + 8));
                        gm_l105 = t541;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l104), (((uint8_t *)&gm_l162) + 8), 40);
                        }
                        {
                            void * t542 = gm_l0;
                            void * t543 = GM_LD(void *, (((uint8_t *)&F.l103) + 32));
                            gm_tl874t2atnlh3 t544 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t543) + 72));
                            gm_t76123gfet73g t545;
                            gm_f_mem_trap_ecogko0((void *)&t545, (void *)NULL, cx, NULL, t542, t544, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l104)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t545);
                            goto gm_fdone;
                        }
                    }
                    void * t546 = gm_l3;
                    uint32_t t547 = GM_LD(uint32_t, ((uint8_t *)&F.l103));
                    void * t548 = gm_l0;
                    gm_b16_8 t549 = gm_l105;
                    gm_b16_8 t550 = GM_LD(gm_b16_8, ((uint8_t *)&t549));
                    uint64_t t551 = gm_f_rd_word_8flcq6o(t548, t550);
                    GM_ST(uint64_t, (((uint8_t *)t546) + (uintptr_t)t547 * 8), t551);
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t552 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t553 = (uint8_t)(t552 == ((uint8_t)17ULL));
                    if (!t553) {
                        goto gm_lb21;
                    }
                    {
                        memmove(((uint8_t *)&F.l106), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 40);
                    }
                    {
                        void * t554 = gm_l0;
                        void * t555 = (void *)(((uint8_t *)t554) + 112);
                        void * t556 = gm_l3;
                        uint32_t t557 = GM_LD(uint32_t, ((uint8_t *)&F.l106));
                        uint64_t t558 = GM_LD(uint64_t, (((uint8_t *)t556) + (uintptr_t)t557 * 8));
                        void * t559 = gm_l3;
                        uint32_t t560 = GM_LD(uint32_t, (((uint8_t *)&F.l106) + 4));
                        uint64_t t561 = GM_LD(uint64_t, (((uint8_t *)t559) + (uintptr_t)t560 * 8));
                        uint64_t t562 = GM_LD(uint64_t, (((uint8_t *)&F.l106) + 8));
                        uint64_t t563 = (uint64_t)((uint64_t)t561 * (uint64_t)t562);
                        uint64_t t564 = (uint64_t)((uint64_t)t558 + (uint64_t)t563);
                        uint32_t t565 = GM_LD(uint32_t, (((uint8_t *)&F.l106) + 16));
                        uint64_t t566 = (uint64_t)t565;
                        uint32_t t567 = GM_LD(uint32_t, (((uint8_t *)&F.l106) + 20));
                        uint64_t t568 = (uint64_t)t567;
                        gm_f_write_view_pebit6h((void *)&gm_l163, t555, t564, t566, t568);
                    }
                    uint8_t t569 = (uint8_t)!((((uint8_t *)&gm_l163))[0] != 0);
                    if (t569) {
                        gm_b16_8 t570 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l163) + 8));
                        gm_l108 = t570;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l107), (((uint8_t *)&gm_l163) + 8), 40);
                        }
                        {
                            void * t571 = gm_l0;
                            void * t572 = GM_LD(void *, (((uint8_t *)&F.l106) + 32));
                            gm_tl874t2atnlh3 t573 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t572) + 72));
                            gm_t76123gfet73g t574;
                            gm_f_mem_trap_ecogko0((void *)&t574, (void *)NULL, cx, NULL, t571, t573, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l107)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t574);
                            goto gm_fdone;
                        }
                    }
                    void * t575 = gm_l0;
                    gm_b16_8 t576 = gm_l108;
                    void * t577 = gm_l3;
                    uint32_t t578 = GM_LD(uint32_t, (((uint8_t *)&F.l106) + 24));
                    uint64_t t579 = GM_LD(uint64_t, (((uint8_t *)t577) + (uintptr_t)t578 * 8));
                    gm_f_wr_word_npte9fs(t575, t576, t579);
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t580 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t581 = (uint8_t)(t580 == ((uint8_t)18ULL));
                    if (!t581) {
                        goto gm_lb22;
                    }
                    gm_t4h1llua034m2 t582 = GM_LD(gm_t4h1llua034m2, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l109 = t582;
                    uint32_t t583 = GM_LD(uint32_t, ((uint8_t *)&gm_l109));
                    uint64_t t584 = (uint64_t)t583;
                    gm_l110 = t584;
                    void * t585 = gm_l3;
                    uint64_t t586 = gm_l110;
                    void * t587 = gm_l3;
                    uint64_t t588 = gm_l110;
                    uint64_t t589 = GM_LD(uint64_t, (((uint8_t *)t587) + (uintptr_t)t588 * 8));
                    void * t590 = gm_l3;
                    uint32_t t591 = GM_LD(uint32_t, (((uint8_t *)&gm_l109) + 4));
                    uint64_t t592 = GM_LD(uint64_t, (((uint8_t *)t590) + (uintptr_t)t591 * 8));
                    uint64_t t593 = GM_LD(uint64_t, (((uint8_t *)&gm_l109) + 8));
                    uint64_t t594 = (uint64_t)((uint64_t)t592 * (uint64_t)t593);
                    uint64_t t595 = (uint64_t)((uint64_t)t589 + (uint64_t)t594);
                    GM_ST(uint64_t, (((uint8_t *)t585) + (uintptr_t)t586 * 8), t595);
                    goto gm_lb1;
                }
gm_lb22:;
            }
            {
                {
                    uint8_t t596 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t597 = (uint8_t)(t596 == ((uint8_t)19ULL));
                    if (!t597) {
                        goto gm_lb23;
                    }
                    uint32_t t598 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l111 = t598;
                    uint64_t t599 = GM_LD(uint64_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l112 = t599;
                    void * t600 = gm_l3;
                    uint32_t t601 = gm_l111;
                    void * t602 = (void *)(((uint8_t *)t600) + (uintptr_t)t601 * 8);
                    gm_l113 = t602;
                    void * t603 = gm_l113;
                    void * t604 = gm_l113;
                    uint64_t t605 = GM_LD(uint64_t, ((uint8_t *)t604));
                    uint64_t t606 = gm_l112;
                    uint64_t t607 = (uint64_t)((uint64_t)t605 + (uint64_t)t606);
                    GM_ST(uint64_t, ((uint8_t *)t603), t607);
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t608 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t609 = (uint8_t)(t608 == ((uint8_t)26ULL));
                    if (!t609) {
                        goto gm_lb24;
                    }
                    gm_ts6oqppjh0ba3 t610 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l114 = t610;
                    gm_tmn7n0n9raou5 t611 = GM_LD(gm_tmn7n0n9raou5, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l115 = t611;
                    uint32_t t612 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 12));
                    gm_l116 = t612;
                    uint32_t t613 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 16));
                    gm_l117 = t613;
                    uint32_t t614 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 20));
                    gm_l118 = t614;
                    void * t615 = gm_l3;
                    uint32_t t616 = gm_l116;
                    gm_ts6oqppjh0ba3 t617 = gm_l114;
                    gm_tmn7n0n9raou5 t618 = gm_l115;
                    void * t619 = gm_l3;
                    uint32_t t620 = gm_l117;
                    uint64_t t621 = GM_LD(uint64_t, (((uint8_t *)t619) + (uintptr_t)t620 * 8));
                    void * t622 = gm_l3;
                    uint32_t t623 = gm_l118;
                    uint64_t t624 = GM_LD(uint64_t, (((uint8_t *)t622) + (uintptr_t)t623 * 8));
                    uint8_t t625 = gm_f_word_less_l13biee(t617, t618, t621, t624);
                    if (t625) {
                        gm_l164 = ((uint64_t)1ULL);
                    } else {
                        gm_l164 = ((uint64_t)0ULL);
                    }
                    uint64_t t626 = gm_l164;
                    GM_ST(uint64_t, (((uint8_t *)t615) + (uintptr_t)t616 * 8), t626);
                    goto gm_lb1;
                }
gm_lb24:;
                {
                    uint8_t t627 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t628 = (uint8_t)(t627 == ((uint8_t)27ULL));
                    if (!t628) {
                        goto gm_lb25;
                    }
                    memmove(((uint8_t *)&gm_l119), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 24);
                    void * t629 = gm_l3;
                    uint32_t t630 = GM_LD(uint32_t, (((uint8_t *)&gm_l119) + 12));
                    gm_tmn7n0n9raou5 t631 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&gm_l119));
                    void * t632 = gm_l3;
                    uint32_t t633 = GM_LD(uint32_t, (((uint8_t *)&gm_l119) + 16));
                    uint64_t t634 = GM_LD(uint64_t, (((uint8_t *)t632) + (uintptr_t)t633 * 8));
                    void * t635 = gm_l3;
                    uint32_t t636 = GM_LD(uint32_t, (((uint8_t *)&gm_l119) + 20));
                    uint64_t t637 = GM_LD(uint64_t, (((uint8_t *)t635) + (uintptr_t)t636 * 8));
                    uint8_t t638 = gm_f_word_eq_8jc0uot(t631, t634, t637);
                    uint8_t t639 = GM_LD(uint8_t, (((uint8_t *)&gm_l119) + 8));
                    uint8_t t640 = (!(t638 == t639));
                    if (t640) {
                        gm_l165 = ((uint64_t)1ULL);
                    } else {
                        gm_l165 = ((uint64_t)0ULL);
                    }
                    uint64_t t641 = gm_l165;
                    GM_ST(uint64_t, (((uint8_t *)t629) + (uintptr_t)t630 * 8), t641);
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t642 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t643 = (uint8_t)(t642 == ((uint8_t)28ULL));
                    if (!t643) {
                        goto gm_lb26;
                    }
                    uint32_t t644 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l120 = t644;
                    uint32_t t645 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l121 = t645;
                    void * t646 = gm_l3;
                    uint32_t t647 = gm_l120;
                    void * t648 = gm_l3;
                    uint32_t t649 = gm_l121;
                    uint64_t t650 = GM_LD(uint64_t, (((uint8_t *)t648) + (uintptr_t)t649 * 8));
                    uint8_t t651 = ((t650 == ((uint64_t)0ULL)));
                    if (t651) {
                        gm_l166 = ((uint64_t)1ULL);
                    } else {
                        gm_l166 = ((uint64_t)0ULL);
                    }
                    uint64_t t652 = gm_l166;
                    GM_ST(uint64_t, (((uint8_t *)t646) + (uintptr_t)t647 * 8), t652);
                    goto gm_lb1;
                }
gm_lb26:;
                {
                    uint8_t t653 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t654 = (uint8_t)(t653 == ((uint8_t)30ULL));
                    if (!t654) {
                        goto gm_lb27;
                    }
                    memmove(((uint8_t *)&F.l122), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 36);
                    void * t655 = gm_l3;
                    uint32_t t656 = GM_LD(uint32_t, (((uint8_t *)&F.l122) + 28));
                    gm_t15hmfia7l7vj t657 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&F.l122));
                    gm_ttovhfee8mf28 t658 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&F.l122) + 12));
                    gm_ttovhfee8mf28 t659 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&F.l122) + 20));
                    void * t660 = gm_l3;
                    uint32_t t661 = GM_LD(uint32_t, (((uint8_t *)&F.l122) + 32));
                    uint64_t t662 = GM_LD(uint64_t, (((uint8_t *)t660) + (uintptr_t)t661 * 8));
                    uint64_t t663 = gm_f_conv_word_5728l0l(t657, GM_CONV(gm_csfd6et11lk21p, t658), GM_CONV(gm_csfd6et11lk21p, t659), t662);
                    GM_ST(uint64_t, (((uint8_t *)t655) + (uintptr_t)t656 * 8), t663);
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t664 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t665 = (uint8_t)(t664 == ((uint8_t)31ULL));
                    if (!t665) {
                        goto gm_lb28;
                    }
                    gm_t4t5k7ie8q2ib t666 = GM_LD(gm_t4t5k7ie8q2ib, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l123 = t666;
                    void * t667 = gm_l3;
                    uint32_t t668 = GM_LD(uint32_t, (((uint8_t *)&gm_l123) + 8));
                    uint8_t t669 = GM_LD(uint8_t, ((uint8_t *)&gm_l123));
                    uint32_t t670 = GM_LD(uint32_t, (((uint8_t *)&gm_l123) + 4));
                    void * t671 = gm_l3;
                    uint32_t t672 = GM_LD(uint32_t, (((uint8_t *)&gm_l123) + 12));
                    uint64_t t673 = GM_LD(uint64_t, (((uint8_t *)t671) + (uintptr_t)t672 * 8));
                    uint64_t t674 = gm_f_int_to_f64_apv3sst(t669, t670, t673);
                    GM_ST(uint64_t, (((uint8_t *)t667) + (uintptr_t)t668 * 8), t674);
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    uint8_t t675 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t676 = (uint8_t)(t675 == ((uint8_t)32ULL));
                    if (!t676) {
                        goto gm_lb29;
                    }
                    memmove(((uint8_t *)&gm_l124), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 32);
                    void * t677 = gm_l3;
                    uint32_t t678 = GM_LD(uint32_t, (((uint8_t *)&gm_l124) + 20));
                    gm_t15hmfia7l7vj t679 = GM_LD(gm_t15hmfia7l7vj, ((uint8_t *)&gm_l124));
                    gm_ttovhfee8mf28 t680 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&gm_l124) + 12));
                    void * t681 = gm_l3;
                    uint32_t t682 = GM_LD(uint32_t, (((uint8_t *)&gm_l124) + 24));
                    uint64_t t683 = GM_LD(uint64_t, (((uint8_t *)t681) + (uintptr_t)t682 * 8));
                    void * t684 = gm_l3;
                    uint32_t t685 = GM_LD(uint32_t, (((uint8_t *)&gm_l124) + 28));
                    uint64_t t686 = GM_LD(uint64_t, (((uint8_t *)t684) + (uintptr_t)t685 * 8));
                    uint64_t t687 = gm_f_bit_word_7ae821g(t679, GM_CONV(gm_csfd6et11lk21p, t680), t683, t686);
                    GM_ST(uint64_t, (((uint8_t *)t677) + (uintptr_t)t678 * 8), t687);
                    goto gm_lb1;
                }
gm_lb29:;
            }
            {
                {
                    uint8_t t688 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t689 = (uint8_t)(t688 == ((uint8_t)33ULL));
                    if (!t689) {
                        goto gm_lb30;
                    }
                    gm_tfd1kqjeh4les t690 = GM_LD(gm_tfd1kqjeh4les, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l125 = t690;
                    void * t691 = gm_l3;
                    uint32_t t692 = GM_LD(uint32_t, (((uint8_t *)&gm_l125) + 4));
                    gm_ts6oqppjh0ba3 t693 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l125));
                    uint8_t t694 = GM_LD(uint8_t, (((uint8_t *)&gm_l125) + 2));
                    void * t695 = gm_l3;
                    uint32_t t696 = GM_LD(uint32_t, (((uint8_t *)&gm_l125) + 8));
                    uint64_t t697 = GM_LD(uint64_t, (((uint8_t *)t695) + (uintptr_t)t696 * 8));
                    void * t698 = gm_l3;
                    uint32_t t699 = GM_LD(uint32_t, (((uint8_t *)&gm_l125) + 12));
                    uint64_t t700 = GM_LD(uint64_t, (((uint8_t *)t698) + (uintptr_t)t699 * 8));
                    uint64_t t701 = gm_f_float_op_osevuqr(t693, t694, t697, t700);
                    GM_ST(uint64_t, (((uint8_t *)t691) + (uintptr_t)t692 * 8), t701);
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    uint8_t t702 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t703 = (uint8_t)(t702 == ((uint8_t)29ULL));
                    if (!t703) {
                        goto gm_lb31;
                    }
                    {
                        memmove(((uint8_t *)&gm_l126), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 32);
                    }
                    {
                        void * t704 = gm_l3;
                        uint32_t t705 = GM_LD(uint32_t, (((uint8_t *)&gm_l126) + 12));
                        void * t706 = gm_l0;
                        gm_t9qkh0rsooc8d t707 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l126));
                        gm_ttovhfee8mf28 t708 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&gm_l126) + 4));
                        void * t709 = gm_l3;
                        uint32_t t710 = GM_LD(uint32_t, (((uint8_t *)&gm_l126) + 16));
                        uint64_t t711 = GM_LD(uint64_t, (((uint8_t *)t709) + (uintptr_t)t710 * 8));
                        void * t712 = GM_LD(void *, (((uint8_t *)&gm_l126) + 24));
                        gm_f_int_un_sm4tv7d((void *)&gm_l167, (void *)NULL, cx, NULL, t706, t707, t708, t711, t712);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t713 = (uint8_t)!((((uint8_t *)&gm_l167))[0] != 0);
                        if (t713) {
                        } else {
                            gm_t76123gfet73g t714 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l167) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t714);
                            goto gm_fdone;
                        }
                        uint64_t t715 = GM_LD(uint64_t, (((uint8_t *)&gm_l167) + 8));
                        GM_ST(uint64_t, (((uint8_t *)t704) + (uintptr_t)t705 * 8), t715);
                    }
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t716 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t717 = (uint8_t)(t716 == ((uint8_t)34ULL));
                    if (!t717) {
                        goto gm_lb32;
                    }
                    uint32_t t718 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l127 = t718;
                    uint32_t t719 = gm_l127;
                    uint64_t t720 = (uint64_t)t719;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                    ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t720);
                    goto gm_fdone;
                }
gm_lb32:;
                {
                    uint8_t t721 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t722 = (uint8_t)(t721 == ((uint8_t)35ULL));
                    if (!t722) {
                        goto gm_lb33;
                    }
                    uint32_t t723 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l128 = t723;
                    uint32_t t724 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l129 = t724;
                    void * t725 = gm_l3;
                    uint32_t t726 = gm_l128;
                    uint64_t t727 = GM_LD(uint64_t, (((uint8_t *)t725) + (uintptr_t)t726 * 8));
                    uint8_t t728 = ((t727 == ((uint64_t)0ULL)));
                    if (t728) {
                        uint32_t t729 = gm_l129;
                        uint64_t t730 = (uint64_t)t729;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t730);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
            }
            {
                {
                    uint8_t t731 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t732 = (uint8_t)(t731 == ((uint8_t)36ULL));
                    if (!t732) {
                        goto gm_lb34;
                    }
                    uint32_t t733 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l130 = t733;
                    uint32_t t734 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l131 = t734;
                    void * t735 = gm_l3;
                    uint32_t t736 = gm_l130;
                    uint64_t t737 = GM_LD(uint64_t, (((uint8_t *)t735) + (uintptr_t)t736 * 8));
                    uint8_t t738 = (!(t737 == ((uint64_t)0ULL)));
                    if (t738) {
                        uint32_t t739 = gm_l131;
                        uint64_t t740 = (uint64_t)t739;
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t740);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t741 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t742 = (uint8_t)(t741 == ((uint8_t)67ULL));
                    if (!t742) {
                        goto gm_lb35;
                    }
                    uint32_t t743 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l132 = t743;
                    uint32_t t744 = GM_LD(uint32_t, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 4));
                    gm_l133 = t744;
                    void * t745 = gm_l3;
                    uint32_t t746 = gm_l132;
                    void * t747 = gm_l3;
                    uint32_t t748 = gm_l133;
                    uint64_t t749 = GM_LD(uint64_t, (((uint8_t *)t747) + (uintptr_t)t748 * 8));
                    GM_ST(uint64_t, (((uint8_t *)t745) + (uintptr_t)t746 * 8), t749);
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t750 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t751 = (uint8_t)(t750 == ((uint8_t)74ULL));
                    if (!t751) {
                        goto gm_lb36;
                    }
                    uint32_t t752 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l134 = t752;
                    void * t753 = gm_l0;
                    uint64_t t754 = GM_LD(uint64_t, ((((uint8_t *)t753) + 1600) + 8));
                    uint8_t t755 = (t754 > ((uint64_t)1ULL));
                    if (t755) {
                        void * t756 = gm_l0;
                        gm_tl874t2atnlh3 t757 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        gm_f_tick_6bsfu3n((void *)&gm_l168, (void *)NULL, cx, NULL, t756, t757);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t758 = (uint8_t)!((((uint8_t *)&gm_l168))[0] != 0);
                        if (t758) {
                        } else {
                            gm_t76123gfet73g t759 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l168) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t759);
                            goto gm_fdone;
                        }
                    }
                    uint32_t t760 = gm_l134;
                    uint64_t t761 = (uint64_t)t760;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
                    ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
                    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t761);
                    goto gm_fdone;
                }
gm_lb36:;
                {
                    uint8_t t762 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t763 = (uint8_t)(t762 == ((uint8_t)65ULL));
                    if (!t763) {
                        goto gm_lb37;
                    }
                    memmove(((uint8_t *)&F.l135), ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8), 40);
                    void * t764 = gm_l3;
                    uint32_t t765 = GM_LD(uint32_t, (((uint8_t *)&F.l135) + 12));
                    uint64_t t766 = GM_LD(uint64_t, (((uint8_t *)t764) + (uintptr_t)t765 * 8));
                    gm_l136 = t766;
                    void * t767 = gm_l3;
                    uint32_t t768 = GM_LD(uint32_t, (((uint8_t *)&F.l135) + 16));
                    uint64_t t769 = GM_LD(uint64_t, (((uint8_t *)t767) + (uintptr_t)t768 * 8));
                    gm_l137 = t769;
                    uint8_t t770 = GM_LD(uint8_t, (((uint8_t *)&F.l135) + 21));
                    if (t770) {
                        uint64_t t771 = gm_l137;
                        uint64_t r772; bool o773 = __builtin_add_overflow(t771, ((uint64_t)1ULL), &r772);
                        uint64_t t774 = o773 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r772;
                        gm_l137 = t774;
                    }
                    uint64_t t775 = gm_l136;
                    uint64_t t776 = gm_l137;
                    uint8_t t777 = (t775 > t776);
                    if (t777) {
                        gm_l169 = ((uint8_t)1);
                    } else {
                        uint8_t t778 = GM_LD(uint8_t, (((uint8_t *)&F.l135) + 20));
                        if (t778) {
                            uint64_t t779 = gm_l137;
                            void * t780 = gm_l3;
                            uint32_t t781 = GM_LD(uint32_t, (((uint8_t *)&F.l135) + 8));
                            uint64_t t782 = GM_LD(uint64_t, (((uint8_t *)t780) + (uintptr_t)t781 * 8));
                            uint8_t t783 = (t779 > t782);
                            gm_l170 = t783;
                        } else {
                            gm_l170 = ((uint8_t)0);
                        }
                        uint8_t t784 = gm_l170;
                        gm_l169 = t784;
                    }
                    uint8_t t785 = gm_l169;
                    if (t785) {
                        void * t786 = gm_l0;
                        void * t787 = GM_LD(void *, (((uint8_t *)&F.l135) + 32));
                        uint64_t t788 = gm_l136;
                        uint64_t t789 = gm_l137;
                        uint8_t t790 = GM_LD(uint8_t, (((uint8_t *)&F.l135) + 20));
                        if (t790) {
                            void * t791 = gm_l3;
                            uint32_t t792 = GM_LD(uint32_t, (((uint8_t *)&F.l135) + 8));
                            uint64_t t793 = GM_LD(uint64_t, (((uint8_t *)t791) + (uintptr_t)t792 * 8));
                            gm_tf5srh4mp4b3i t794;
                            GM_ST(uint8_t, (uint8_t *)&t794 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t794 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t794 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t794), t793);
                            ((uint8_t *)&t794)[8] = 1;
                            gm_l171 = t794;
                        } else {
                            gm_tf5srh4mp4b3i t795;
                            memset(&t795, 0, sizeof t795);
                            gm_l171 = t795;
                        }
                        gm_tf5srh4mp4b3i t796 = gm_l171;
                        gm_t76123gfet73g t797;
                        gm_f_slice_trap_mi62rj9((void *)&t797, (void *)NULL, cx, NULL, t786, t787, t788, t789, t796);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t797);
                        goto gm_fdone;
                    }
                    uint32_t t798 = GM_LD(uint32_t, ((uint8_t *)&F.l135));
                    uint64_t t799 = (uint64_t)t798;
                    gm_l138 = t799;
                    void * t800 = gm_l0;
                    uint64_t t801 = GM_LD(uint64_t, (((uint8_t *)t800) + 104));
                    uint64_t t802 = gm_f_us_cuv01fp(t801);
                    gm_l139 = t802;
                    void * t803 = gm_l0;
                    void * t804 = gm_l3;
                    uint64_t t805 = gm_l138;
                    uint64_t t806 = gm_l139;
                    uint32_t t807 = (uint32_t)t806;
                    void * t808 = gm_l3;
                    uint32_t t809 = GM_LD(uint32_t, (((uint8_t *)&F.l135) + 4));
                    uint64_t t810 = GM_LD(uint64_t, (((uint8_t *)t808) + (uintptr_t)t809 * 8));
                    uint64_t t811 = gm_l136;
                    uint64_t t812 = GM_LD(uint64_t, (((uint8_t *)&F.l135) + 24));
                    uint64_t r813; bool o814 = __builtin_mul_overflow(t811, t812, &r813);
                    if (o814) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 107, 58);
                    uint64_t t815 = r813;
                    uint64_t t816 = (uint64_t)((uint64_t)t810 + (uint64_t)t815);
                    gm_f_st_wr_lfidc38(t803, t804, t805, t807, t816);
                    void * t817 = gm_l0;
                    void * t818 = gm_l3;
                    uint64_t t819 = gm_l138;
                    uint64_t t820 = gm_l139;
                    uint64_t r821; bool o822 = __builtin_add_overflow(t819, t820, &r821);
                    if (o822) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 108, 28);
                    uint64_t t823 = r821;
                    uint64_t t824 = gm_l139;
                    uint32_t t825 = (uint32_t)t824;
                    uint64_t t826 = gm_l137;
                    uint64_t t827 = gm_l136;
                    uint64_t x830 = t826;
                    uint64_t r828 = (uint64_t)(x830 - t827); bool o829 = r828 > x830;
                    if (o829) gm_trap("integer overflow in `-`", gm_src7nelggmsos42, 108, 50);
                    uint64_t t831 = r828;
                    gm_f_st_wr_lfidc38(t817, t818, t823, t825, t831);
                    goto gm_lb1;
                }
gm_lb37:;
            }
            {
                {
                    uint8_t t832 = GM_LD(uint8_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 0));
                    uint8_t t833 = (uint8_t)(t832 == ((uint8_t)63ULL));
                    if (!t833) {
                        goto gm_lb38;
                    }
                    uint32_t t834 = GM_LD(uint32_t, ((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8));
                    gm_l140 = t834;
                    gm_b16_8 t835 = GM_LD(gm_b16_8, (((((uint8_t *)t42) + (uintptr_t)t43 * 56) + 8) + 8));
                    gm_l141 = t835;
                    void * t836 = gm_l3;
                    uint32_t t837 = gm_l140;
                    uint64_t t838 = (uint64_t)t837;
                    void * t839 = gm_f_fat_pnqciib(t836, t838);
                    uint64_t t840 = GM_LD(uint64_t, (((uint8_t *)&gm_l141) + 8));
                    uint64_t t841 = ((uintptr_t)t840) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t842;
                    GM_ST(void *, (uint8_t *)&t842, (void *)(((uint8_t *)t839 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t842 + 8, (uintptr_t)(t841));
                    gm_b16_8 t843 = gm_l141;
                    gm_f_copy_from_f7j6p05(t842, t843);
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    void * t844 = gm_l0;
                    uint32_t t845 = gm_l1;
                    void * t846 = gm_l2;
                    void * t847 = gm_l3;
                    uint64_t t848 = gm_l4;
                    gm_b16_8 t849 = gm_l5;
                    gm_f_vm_free_other_8bhonka((void *)&(*(gm_t833u93mr4iob *)gm_out), (void *)NULL, cx, NULL, t844, t845, t846, t847, t848, t849);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
gm_lb39:;
                gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 8, 5);
            }
        }
gm_lb1:;
    }
    {
        uint64_t t850 = gm_l4;
        uint64_t r851; bool o852 = __builtin_add_overflow(t850, ((uint64_t)1ULL), &r851);
        if (o852) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 113, 5);
        uint64_t t853 = r851;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t853);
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
__attribute__((aligned(4))) __attribute__((noinline)) void gm_f_vm_free_other_8bhonka(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3, uint64_t a4, gm_b16_8 a5) {
    struct gm_fr_vm_free_other_8bhonka F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    void * gm_l2; /* code */
    void * gm_l3; /* regs */
    uint64_t gm_l4; /* pc */
    gm_b16_8 gm_l5; /* dst */
    gm_tbeu0qv6bbs2s gm_l8; /* x */
    uint32_t gm_l9; /* d */
    uint32_t gm_l10; /* src */
    uint32_t gm_l11; /* size */
    uint64_t gm_l12; /* k */
    uint32_t gm_l13; /* r */
    uint32_t gm_l14; /* at */
    uint32_t gm_l15; /* size */
    uint32_t gm_l16; /* at */
    uint32_t gm_l17; /* size */
    uint32_t gm_l18; /* r */
    gm_tbeu0qv6bbs2s gm_l19; /* x */
    uint32_t gm_l20; /* at */
    void * gm_l21; /* n */
    uint64_t gm_l22; /* pb */
    gm_b16_8 gm_l23; /* bytes */
    gm_b16_8 gm_l24; /* bytes */
    gm_tn3qmqcq7vsk9 gm_l25; /* x */
    gm_tn3qmqcq7vsk9 gm_l26; /* x */
    uint32_t gm_l27; /* r */
    uint32_t gm_l28; /* local */
    void * gm_l29; /* n */
    uint32_t gm_l30; /* r */
    uint32_t gm_l31; /* local */
    uint32_t gm_l32; /* size */
    uint64_t gm_l33; /* addr */
    gm_t0m68qtp7uj1u gm_l34; /* x */
    uint64_t gm_l35; /* addr */
    gm_t2doi72kmmlil gm_l36; /* b */
    gm_b16_8 gm_l37; /* d */
    gm_t04llc5uen0qo gm_l38; /* x */
    gm_b16_8 gm_l40; /* b */
    gm_t04llc5uen0qo gm_l41; /* x */
    gm_b16_8 gm_l43; /* b */
    uint32_t gm_l44; /* r */
    uint64_t gm_l45; /* align */
    void * gm_l46; /* n */
    uint64_t gm_l47; /* addr */
    uint32_t gm_l48; /* at */
    gm_t88rcucg1b7uk gm_l49; /* ty */
    uint8_t gm_l50; /* is_result */
    void * gm_l51; /* n */
    uint32_t gm_l53; /* at */
    uint8_t gm_l54; /* has_msg */
    void * gm_l55; /* n */
    gm_b16_8 gm_l56; /* msg */
    void * gm_l57; /* n */
    uint32_t gm_l58; /* at */
    uint32_t gm_l59; /* size */
    void * gm_l60; /* g */
    gm_t6cngq8lhim84 gm_l61; /* x */
    uint64_t gm_l62; /* lo */
    uint64_t gm_l63; /* hi */
    uint32_t gm_l64; /* to */
    uint32_t gm_l65; /* at */
    uint32_t gm_l66; /* d */
    uint32_t gm_l67; /* size */
    uint32_t gm_l68; /* at */
    uint32_t gm_l69; /* d */
    uint32_t gm_l70; /* src */
    uint32_t gm_l71; /* size */
    gm_tn3qmqcq7vsk9 gm_l72; /* x */
    void * gm_l73; /* up */
    uint32_t gm_l74; /* rel */
    gm_tn3qmqcq7vsk9 gm_l75; /* x */
    void * gm_l76; /* up */
    uint32_t gm_l77; /* rel */
    uint32_t gm_l78; /* r */
    uint32_t gm_l79; /* levels */
    uint32_t gm_l80; /* local */
    void * gm_l81; /* n */
    void * gm_l82; /* up */
    uint32_t gm_l83; /* r */
    uint64_t gm_l84; /* decl */
    void * gm_l85; /* n */
    uint32_t gm_l86; /* r */
    gm_tl874t2atnlh3 gm_l87; /* span */
    void * gm_l88; /* n */
    GM_STACK_CHECK(&F, 6830u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tcfa6l7reoosn gm_l89;
    gm_tcfa6l7reoosn gm_l90;
    gm_tcfa6l7reoosn gm_l91;
    gm_tcfa6l7reoosn gm_l92;
    gm_t833u93mr4iob gm_l93;
    gm_t833u93mr4iob gm_l94;
    gm_t833u93mr4iob gm_l95;
    gm_tcfa6l7reoosn gm_l96;
    gm_t833u93mr4iob gm_l97;
    gm_t833u93mr4iob gm_l98;
    gm_t833u93mr4iob gm_l99;
    gm_t833u93mr4iob gm_l100;
    gm_tcfa6l7reoosn gm_l101;
    gm_t934k1j7u70ct gm_l102;
    gm_t934k1j7u70ct gm_l103;
    gm_tgglga8ro3isc gm_l104;
    gm_tl572d7579hns gm_l105;
    gm_td0ept12e7q8b gm_l106;
    gm_tcfa6l7reoosn gm_l107;
    uint8_t gm_l108;
    uint8_t gm_l109;
    gm_tf5srh4mp4b3i gm_l110;
    gm_tqheog0s00pcc gm_l111;
    uint32_t gm_l112;
    gm_tcfa6l7reoosn gm_l113;
    gm_tqheog0s00pcc gm_l114;
    uint32_t gm_l115;
    gm_tcfa6l7reoosn gm_l116;
    gm_tqheog0s00pcc gm_l117;
    gm_t833u93mr4iob gm_l118;
    gm_t833u93mr4iob gm_l119;
    gm_t833u93mr4iob gm_l120;
    {
        void * t39 = gm_l2;
        void * t40 = GM_LD(void *, ((uint8_t *)t39));
        uint64_t t41 = gm_l4;
        {
            {
                {
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)56ULL));
                    if (!t43) {
                        goto gm_lb2;
                    }
                    {
                        memmove(((uint8_t *)&F.l6), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 40);
                    }
                    {
                        void * t44 = gm_l0;
                        uint32_t t45 = gm_l1;
                        void * t46 = gm_l2;
                        uint32_t t47 = GM_LD(uint32_t, ((uint8_t *)&F.l6));
                        gm_b16_8 t48 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 8));
                        gm_tj2m9dbh1ekv6 t49 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&F.l6) + 24));
                        void * t50 = GM_LD(void *, (((uint8_t *)&F.l6) + 32));
                        void * t51 = gm_l3;
                        gm_b16_8 t52 = gm_l5;
                        gm_f_vm_call_4qtucni((void *)&gm_l89, (void *)NULL, cx, NULL, t44, t45, t46, t47, t48, t49, t50, t51, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l89))[0] != 0);
                    if (t53) {
                    } else {
                        gm_t76123gfet73g t54 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l89) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t54);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t55 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t56 = (uint8_t)(t55 == ((uint8_t)57ULL));
                    if (!t56) {
                        goto gm_lb3;
                    }
                    {
                        memmove(((uint8_t *)&F.l7), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 48);
                    }
                    {
                        void * t57 = gm_l0;
                        uint32_t t58 = gm_l1;
                        void * t59 = gm_l2;
                        uint32_t t60 = GM_LD(uint32_t, ((uint8_t *)&F.l7));
                        void * t61 = GM_LD(void *, (((uint8_t *)&F.l7) + 8));
                        gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                        gm_tj2m9dbh1ekv6 t63 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&F.l7) + 32));
                        void * t64 = GM_LD(void *, (((uint8_t *)&F.l7) + 40));
                        void * t65 = gm_l3;
                        gm_b16_8 t66 = gm_l5;
                        gm_f_vm_call_value_1i7jpa4((void *)&gm_l90, (void *)NULL, cx, NULL, t57, t58, t59, t60, t61, t62, t63, t64, t65, t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t67 = (uint8_t)!((((uint8_t *)&gm_l90))[0] != 0);
                    if (t67) {
                    } else {
                        gm_t76123gfet73g t68 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l90) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t68);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)59ULL));
                    if (!t70) {
                        goto gm_lb4;
                    }
                    {
                        memmove(((uint8_t *)&gm_l8), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t71 = gm_l0;
                        uint32_t t72 = gm_l1;
                        void * t73 = gm_l2;
                        gm_b16_8 t74 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                        gm_tj2m9dbh1ekv6 t75 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&gm_l8) + 16));
                        void * t76 = GM_LD(void *, (((uint8_t *)&gm_l8) + 24));
                        void * t77 = gm_l3;
                        gm_b16_8 t78 = gm_l5;
                        gm_f_vm_perform_s5bnoeo((void *)&gm_l91, (void *)NULL, cx, NULL, t71, t72, t73, t74, t75, t76, t77, t78);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t79 = (uint8_t)!((((uint8_t *)&gm_l91))[0] != 0);
                    if (t79) {
                    } else {
                        gm_t76123gfet73g t80 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l91) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t80);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb4:;
            }
            {
                {
                    uint8_t t81 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t82 = (uint8_t)(t81 == ((uint8_t)60ULL));
                    if (!t82) {
                        goto gm_lb5;
                    }
                    uint32_t t83 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l9 = t83;
                    uint32_t t84 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l10 = t84;
                    uint32_t t85 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l11 = t85;
                    uint32_t t86 = gm_l11;
                    uint64_t t87 = (uint64_t)t86;
                    gm_l12 = t87;
                    void * t88 = gm_l3;
                    uint32_t t89 = gm_l9;
                    uint64_t t90 = (uint64_t)t89;
                    void * t91 = gm_f_fat_pnqciib(t88, t90);
                    uint64_t t92 = gm_l12;
                    uint64_t t93 = ((uintptr_t)t92) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t94;
                    GM_ST(void *, (uint8_t *)&t94, (void *)(((uint8_t *)t91 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(t93));
                    void * t95 = gm_l3;
                    uint32_t t96 = gm_l10;
                    uint64_t t97 = (uint64_t)t96;
                    void * t98 = gm_f_fat_pnqciib(t95, t97);
                    uint64_t t99 = gm_l12;
                    uint64_t t100 = ((uintptr_t)t99) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t101;
                    GM_ST(void *, (uint8_t *)&t101, (void *)(((uint8_t *)t98 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(t100));
                    gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                    gm_f_copy_from_f7j6p05(t94, t102);
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)61ULL));
                    if (!t104) {
                        goto gm_lb6;
                    }
                    uint32_t t105 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l13 = t105;
                    uint32_t t106 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l14 = t106;
                    uint32_t t107 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l15 = t107;
                    void * t108 = gm_l3;
                    uint32_t t109 = gm_l13;
                    void * t110 = gm_l0;
                    void * t111 = gm_l3;
                    uint32_t t112 = gm_l14;
                    uint64_t t113 = (uint64_t)t112;
                    uint32_t t114 = gm_l15;
                    uint64_t t115 = gm_f_st_rd_pllmvg8(t110, t111, t113, t114);
                    GM_ST(uint64_t, (((uint8_t *)t108) + (uintptr_t)t109 * 8), t115);
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t116 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)62ULL));
                    if (!t117) {
                        goto gm_lb7;
                    }
                    uint32_t t118 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l16 = t118;
                    uint32_t t119 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l17 = t119;
                    uint32_t t120 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l18 = t120;
                    void * t121 = gm_l0;
                    void * t122 = gm_l3;
                    uint32_t t123 = gm_l16;
                    uint64_t t124 = (uint64_t)t123;
                    uint32_t t125 = gm_l17;
                    void * t126 = gm_l3;
                    uint32_t t127 = gm_l18;
                    uint64_t t128 = GM_LD(uint64_t, (((uint8_t *)t126) + (uintptr_t)t127 * 8));
                    gm_f_st_wr_lfidc38(t121, t122, t124, t125, t128);
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    uint8_t t129 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t130 = (uint8_t)(t129 == ((uint8_t)54ULL));
                    if (!t130) {
                        goto gm_lb8;
                    }
                    {
                        memmove(((uint8_t *)&gm_l19), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t131 = gm_l0;
                        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                        gm_tj2m9dbh1ekv6 t133 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&gm_l19) + 16));
                        void * t134 = GM_LD(void *, (((uint8_t *)&gm_l19) + 24));
                        void * t135 = gm_l3;
                        gm_b16_8 t136 = gm_l5;
                        gm_f_vm_builtin_hhh2ek5((void *)&gm_l92, (void *)NULL, cx, NULL, t131, t132, t133, t134, t135, t136);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t137 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                    if (t137) {
                    } else {
                        gm_t76123gfet73g t138 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l92) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t138);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb8:;
                {
                    uint8_t t139 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t140 = (uint8_t)(t139 == ((uint8_t)55ULL));
                    if (!t140) {
                        goto gm_lb9;
                    }
                    uint32_t t141 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l20 = t141;
                    void * t142 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l21 = t142;
                    void * t143 = gm_l0;
                    uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)t143) + 104));
                    uint64_t t145 = gm_f_us_cuv01fp(t144);
                    gm_l22 = t145;
                    void * t146 = gm_l21;
                    {
                        {
                            uint8_t t147 = GM_LD(uint8_t, (((uint8_t *)t146) + 0));
                            uint8_t t148 = (uint8_t)(t147 == ((uint8_t)3ULL));
                            if (!t148) {
                                goto gm_lb11;
                            }
                            gm_b16_8 t149 = GM_LD(gm_b16_8, (((uint8_t *)t146) + 8));
                            gm_l23 = t149;
                            void * t150 = gm_l0;
                            void * t151 = gm_l3;
                            uint32_t t152 = gm_l20;
                            uint64_t t153 = (uint64_t)t152;
                            void * t154 = gm_f_fat_pnqciib(t151, t153);
                            uint64_t t155 = gm_l22;
                            uint64_t r156; bool o157 = __builtin_mul_overflow(((uint64_t)2ULL), t155, &r156);
                            if (o157) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 133, 68);
                            uint64_t t158 = r156;
                            uint64_t t159 = ((uintptr_t)t158) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t160;
                            GM_ST(void *, (uint8_t *)&t160, (void *)(((uint8_t *)t154 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t160 + 8, (uintptr_t)(t159));
                            void * t161 = gm_l0;
                            void * t162 = gm_l21;
                            gm_tl874t2atnlh3 t163 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t162) + 72));
                            gm_b16_8 t164 = gm_l23;
                            gm_f_string_literal_337m6cd((void *)&gm_l93, (void *)NULL, cx, NULL, t161, t163, t164, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t165 = (uint8_t)!((((uint8_t *)&gm_l93))[0] != 0);
                            if (t165) {
                            } else {
                                gm_t76123gfet73g t166 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l93) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t166);
                                goto gm_fdone;
                            }
                            uint64_t t167 = GM_LD(uint64_t, (((uint8_t *)&gm_l93) + 8));
                            uint64_t t168 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                            uint64_t t169 = (uint64_t)t168;
                            gm_f_put_slice_ko14loi(t150, t160, t167, t169);
                            goto gm_lb10;
                        }
gm_lb11:;
                        {
                            uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)t146) + 0));
                            uint8_t t171 = (uint8_t)(t170 == ((uint8_t)4ULL));
                            if (!t171) {
                                goto gm_lb12;
                            }
                            gm_b16_8 t172 = GM_LD(gm_b16_8, (((uint8_t *)t146) + 8));
                            gm_l24 = t172;
                            void * t173 = gm_l0;
                            void * t174 = gm_l3;
                            uint32_t t175 = gm_l20;
                            uint64_t t176 = (uint64_t)t175;
                            void * t177 = gm_f_fat_pnqciib(t174, t176);
                            uint64_t t178 = gm_l22;
                            uint64_t t179 = ((uintptr_t)t178) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t180;
                            GM_ST(void *, (uint8_t *)&t180, (void *)(((uint8_t *)t177 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(t179));
                            void * t181 = gm_l0;
                            void * t182 = gm_l21;
                            gm_tl874t2atnlh3 t183 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t182) + 72));
                            gm_b16_8 t184 = gm_l24;
                            gm_f_string_literal_337m6cd((void *)&gm_l94, (void *)NULL, cx, NULL, t181, t183, t184, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t185 = (uint8_t)!((((uint8_t *)&gm_l94))[0] != 0);
                            if (t185) {
                            } else {
                                gm_t76123gfet73g t186 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l94) + 8));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t186);
                                goto gm_fdone;
                            }
                            uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l94) + 8));
                            gm_f_put_ptr_188p3mm(t173, t180, t187);
                            goto gm_lb10;
                        }
gm_lb12:;
                        {
                            goto gm_lb10;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 132, 13);
                    }
gm_lb10:;
                    goto gm_lb1;
                }
gm_lb9:;
            }
            {
                {
                    uint8_t t188 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t189 = (uint8_t)(t188 == ((uint8_t)5ULL));
                    if (!t189) {
                        goto gm_lb14;
                    }
                    {
                        memmove(((uint8_t *)&gm_l25), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t190 = gm_l3;
                        uint32_t t191 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                        void * t192 = gm_l0;
                        void * t193 = gm_l3;
                        void * t194 = gm_l2;
                        uint32_t t195 = GM_LD(uint32_t, (((uint8_t *)t194) + 88));
                        uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)t193) + (uintptr_t)t195 * 8));
                        uint64_t t197 = gm_f_us_cuv01fp(t196);
                        void * t198 = GM_INT_TO_PTR(t197);
                        uint32_t t199 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 4));
                        uint32_t t200 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 8));
                        uint32_t t201 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 12));
                        uint32_t t202 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 16));
                        uint32_t t203 = GM_LD(uint32_t, (((uint8_t *)&gm_l25) + 20));
                        void * t204 = GM_LD(void *, (((uint8_t *)&gm_l25) + 24));
                        gm_f_vm_upvar_at_ss4bvoh((void *)&gm_l95, (void *)NULL, cx, NULL, t192, t198, t199, t200, t201, t202, t203, t204);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t205 = (uint8_t)!((((uint8_t *)&gm_l95))[0] != 0);
                        if (t205) {
                        } else {
                            gm_t76123gfet73g t206 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l95) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t206);
                            goto gm_fdone;
                        }
                        uint64_t t207 = GM_LD(uint64_t, (((uint8_t *)&gm_l95) + 8));
                        GM_ST(uint64_t, (((uint8_t *)t190) + (uintptr_t)t191 * 8), t207);
                    }
                    goto gm_lb1;
                }
gm_lb14:;
                {
                    uint8_t t208 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t209 = (uint8_t)(t208 == ((uint8_t)11ULL));
                    if (!t209) {
                        goto gm_lb15;
                    }
                    {
                        memmove(((uint8_t *)&gm_l26), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t210 = gm_l0;
                        void * t211 = gm_l3;
                        void * t212 = gm_l2;
                        uint32_t t213 = GM_LD(uint32_t, (((uint8_t *)t212) + 88));
                        uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)t211) + (uintptr_t)t213 * 8));
                        uint64_t t215 = gm_f_us_cuv01fp(t214);
                        void * t216 = GM_INT_TO_PTR(t215);
                        uint32_t t217 = GM_LD(uint32_t, ((uint8_t *)&gm_l26));
                        uint32_t t218 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 4));
                        uint32_t t219 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 8));
                        uint32_t t220 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 12));
                        uint32_t t221 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 16));
                        void * t222 = gm_l3;
                        uint32_t t223 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 20));
                        uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)t222) + (uintptr_t)t223 * 8));
                        void * t225 = GM_LD(void *, (((uint8_t *)&gm_l26) + 24));
                        gm_f_vm_set_upvar_at_1tld6eo((void *)&gm_l96, (void *)NULL, cx, NULL, t210, t216, t217, t218, t219, t220, t221, t224, t225);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t226 = (uint8_t)!((((uint8_t *)&gm_l96))[0] != 0);
                    if (t226) {
                    } else {
                        gm_t76123gfet73g t227 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l96) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t227);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t228 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t229 = (uint8_t)(t228 == ((uint8_t)66ULL));
                    if (!t229) {
                        goto gm_lb16;
                    }
                    uint32_t t230 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l27 = t230;
                    uint32_t t231 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l28 = t231;
                    void * t232 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l29 = t232;
                    void * t233 = gm_l3;
                    uint32_t t234 = gm_l27;
                    void * t235 = gm_l0;
                    void * t236 = gm_l2;
                    void * t237 = gm_l3;
                    uint32_t t238 = gm_l28;
                    void * t239 = gm_l29;
                    gm_tl874t2atnlh3 t240 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t239) + 72));
                    gm_f_vm_hidden_addr_h90v4bj((void *)&gm_l97, (void *)NULL, cx, NULL, t235, t236, t237, t238, t240);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t241 = (uint8_t)!((((uint8_t *)&gm_l97))[0] != 0);
                    if (t241) {
                    } else {
                        gm_t76123gfet73g t242 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l97) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t242);
                        goto gm_fdone;
                    }
                    uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l97) + 8));
                    GM_ST(uint64_t, (((uint8_t *)t233) + (uintptr_t)t234 * 8), t243);
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t244 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t245 = (uint8_t)(t244 == ((uint8_t)1ULL));
                    if (!t245) {
                        goto gm_lb17;
                    }
                    uint32_t t246 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l30 = t246;
                    uint32_t t247 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l31 = t247;
                    uint32_t t248 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 12));
                    gm_l32 = t248;
                    {
                        void * t249 = gm_l0;
                        void * t250 = gm_l2;
                        void * t251 = gm_l3;
                        uint32_t t252 = gm_l31;
                        gm_tl874t2atnlh3 t253 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        gm_f_vm_hidden_addr_h90v4bj((void *)&gm_l98, (void *)NULL, cx, NULL, t249, t250, t251, t252, t253);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t254 = (uint8_t)!((((uint8_t *)&gm_l98))[0] != 0);
                    if (t254) {
                    } else {
                        gm_t76123gfet73g t255 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l98) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t255);
                        goto gm_fdone;
                    }
                    uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)&gm_l98) + 8));
                    gm_l33 = t256;
                    {
                        void * t257 = gm_l3;
                        uint32_t t258 = gm_l30;
                        void * t259 = gm_l0;
                        gm_tl874t2atnlh3 t260 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                        uint64_t t261 = gm_l33;
                        void * t262 = gm_l2;
                        void * t263 = GM_LD(void *, (((uint8_t *)t262) + 64));
                        void * t264 = GM_LD(void *, (((uint8_t *)t263) + 96));
                        uint64_t t265 = GM_LD(uint64_t, ((((uint8_t *)t263) + 96) + 8));
                        uint32_t t266 = gm_l31;
                        if ((uintptr_t)t266 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t266, t265, gm_src7nelggmsos42, 144, 59);
                        uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)t264) + (uintptr_t)t266 * 8));
                        uint32_t t268 = gm_l32;
                        uint64_t t269 = (uint64_t)t268;
                        gm_f_load_word_ud3iuha((void *)&gm_l99, (void *)NULL, cx, NULL, t259, t260, t261, t267, t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t270 = (uint8_t)!((((uint8_t *)&gm_l99))[0] != 0);
                        if (t270) {
                        } else {
                            gm_t76123gfet73g t271 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l99) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t271);
                            goto gm_fdone;
                        }
                        uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l99) + 8));
                        GM_ST(uint64_t, (((uint8_t *)t257) + (uintptr_t)t258 * 8), t272);
                    }
                    goto gm_lb1;
                }
gm_lb17:;
                {
                    uint8_t t273 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t274 = (uint8_t)(t273 == ((uint8_t)2ULL));
                    if (!t274) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&gm_l34), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 24);
                    }
                    {
                        void * t275 = gm_l0;
                        void * t276 = gm_l2;
                        void * t277 = gm_l3;
                        uint32_t t278 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                        void * t279 = GM_LD(void *, (((uint8_t *)&gm_l34) + 16));
                        gm_tl874t2atnlh3 t280 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t279) + 72));
                        gm_f_vm_hidden_addr_h90v4bj((void *)&gm_l100, (void *)NULL, cx, NULL, t275, t276, t277, t278, t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t281 = (uint8_t)!((((uint8_t *)&gm_l100))[0] != 0);
                    if (t281) {
                    } else {
                        gm_t76123gfet73g t282 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l100) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t282);
                        goto gm_fdone;
                    }
                    uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l100) + 8));
                    gm_l35 = t283;
                    memset(((uint8_t *)&gm_l36), 0, 8);
                    void * t284 = (void *)((uint8_t *)&gm_l36);
                    uint32_t t285 = GM_LD(uint32_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t286 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t287 = (uintptr_t)t285;
                    if (t286 > t287 || t287 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t286, t287, ((uint64_t)8ULL), gm_src7nelggmsos42, 149, 18);
                    uint64_t t288 = ((uintptr_t)t285) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t289;
                    GM_ST(void *, (uint8_t *)&t289, (void *)(((uint8_t *)t284 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t289 + 8, (uintptr_t)(t288));
                    gm_l37 = t289;
                    void * t290 = gm_l0;
                    gm_b16_8 t291 = gm_l37;
                    void * t292 = gm_l3;
                    uint32_t t293 = GM_LD(uint32_t, (((uint8_t *)&gm_l34) + 12));
                    uint64_t t294 = GM_LD(uint64_t, (((uint8_t *)t292) + (uintptr_t)t293 * 8));
                    gm_f_wr_word_npte9fs(t290, t291, t294);
                    {
                        void * t295 = gm_l0;
                        void * t296 = GM_LD(void *, (((uint8_t *)&gm_l34) + 16));
                        gm_tl874t2atnlh3 t297 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t296) + 72));
                        uint64_t t298 = gm_l35;
                        void * t299 = gm_l2;
                        void * t300 = GM_LD(void *, (((uint8_t *)t299) + 64));
                        void * t301 = GM_LD(void *, (((uint8_t *)t300) + 96));
                        uint64_t t302 = GM_LD(uint64_t, ((((uint8_t *)t300) + 96) + 8));
                        uint32_t t303 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                        if ((uintptr_t)t303 >= (uintptr_t)(t302)) gm_trap_index((uintptr_t)t303, t302, gm_src7nelggmsos42, 151, 44);
                        uint64_t t304 = GM_LD(uint64_t, (((uint8_t *)t301) + (uintptr_t)t303 * 8));
                        gm_b16_8 t305 = gm_l37;
                        gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
                        gm_f_store_at_ktabiji((void *)&gm_l101, (void *)NULL, cx, NULL, t295, t297, t298, t304, t306);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t307 = (uint8_t)!((((uint8_t *)&gm_l101))[0] != 0);
                    if (t307) {
                    } else {
                        gm_t76123gfet73g t308 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l101) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t308);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                {
                    uint8_t t309 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t310 = (uint8_t)(t309 == ((uint8_t)37ULL));
                    if (!t310) {
                        goto gm_lb19;
                    }
                    {
                        memmove(((uint8_t *)&gm_l38), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t311 = gm_l0;
                        void * t312 = (void *)(((uint8_t *)t311) + 112);
                        void * t313 = gm_l3;
                        uint32_t t314 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 4));
                        uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)t313) + (uintptr_t)t314 * 8));
                        uint32_t t316 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 8));
                        uint64_t t317 = (uint64_t)t316;
                        uint64_t t318 = (uint64_t)((uint64_t)t315 + (uint64_t)t317);
                        uint32_t t319 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 12));
                        uint64_t t320 = (uint64_t)t319;
                        uint32_t t321 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 16));
                        uint64_t t322 = (uint64_t)t321;
                        gm_f_read_u6r4vns((void *)&gm_l102, t312, t318, t320, t322);
                    }
                    uint8_t t323 = (uint8_t)!((((uint8_t *)&gm_l102))[0] != 0);
                    if (t323) {
                        gm_b16_8 t324 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l102) + 8));
                        gm_l40 = t324;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l39), (((uint8_t *)&gm_l102) + 8), 40);
                        }
                        {
                            void * t325 = gm_l0;
                            void * t326 = GM_LD(void *, (((uint8_t *)&gm_l38) + 24));
                            gm_tl874t2atnlh3 t327 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t326) + 72));
                            gm_t76123gfet73g t328;
                            gm_f_mem_trap_ecogko0((void *)&t328, (void *)NULL, cx, NULL, t325, t327, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l39)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t328);
                            goto gm_fdone;
                        }
                    }
                    void * t329 = gm_l3;
                    uint32_t t330 = GM_LD(uint32_t, ((uint8_t *)&gm_l38));
                    uint64_t t331 = (uint64_t)t330;
                    void * t332 = gm_f_fat_pnqciib(t329, t331);
                    uint32_t t333 = GM_LD(uint32_t, (((uint8_t *)&gm_l38) + 12));
                    uint64_t t334 = ((uintptr_t)t333) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t335;
                    GM_ST(void *, (uint8_t *)&t335, (void *)(((uint8_t *)t332 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(t334));
                    gm_b16_8 t336 = gm_l40;
                    gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&t336));
                    gm_f_copy_from_f7j6p05(t335, t337);
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t338 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t339 = (uint8_t)(t338 == ((uint8_t)38ULL));
                    if (!t339) {
                        goto gm_lb20;
                    }
                    {
                        memmove(((uint8_t *)&gm_l41), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t340 = gm_l0;
                        void * t341 = (void *)(((uint8_t *)t340) + 112);
                        void * t342 = gm_l3;
                        uint32_t t343 = GM_LD(uint32_t, ((uint8_t *)&gm_l41));
                        uint64_t t344 = GM_LD(uint64_t, (((uint8_t *)t342) + (uintptr_t)t343 * 8));
                        uint32_t t345 = GM_LD(uint32_t, (((uint8_t *)&gm_l41) + 4));
                        uint64_t t346 = (uint64_t)t345;
                        uint64_t t347 = (uint64_t)((uint64_t)t344 + (uint64_t)t346);
                        uint32_t t348 = GM_LD(uint32_t, (((uint8_t *)&gm_l41) + 12));
                        uint64_t t349 = (uint64_t)t348;
                        uint32_t t350 = GM_LD(uint32_t, (((uint8_t *)&gm_l41) + 16));
                        uint64_t t351 = (uint64_t)t350;
                        gm_f_write_view_pebit6h((void *)&gm_l103, t341, t347, t349, t351);
                    }
                    uint8_t t352 = (uint8_t)!((((uint8_t *)&gm_l103))[0] != 0);
                    if (t352) {
                        gm_b16_8 t353 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l103) + 8));
                        gm_l43 = t353;
                    } else {
                        {
                            memmove(((uint8_t *)&F.l42), (((uint8_t *)&gm_l103) + 8), 40);
                        }
                        {
                            void * t354 = gm_l0;
                            void * t355 = GM_LD(void *, (((uint8_t *)&gm_l41) + 24));
                            gm_tl874t2atnlh3 t356 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t355) + 72));
                            gm_t76123gfet73g t357;
                            gm_f_mem_trap_ecogko0((void *)&t357, (void *)NULL, cx, NULL, t354, t356, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l42)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t357);
                            goto gm_fdone;
                        }
                    }
                    gm_b16_8 t358 = gm_l43;
                    void * t359 = gm_l3;
                    uint32_t t360 = GM_LD(uint32_t, (((uint8_t *)&gm_l41) + 8));
                    uint64_t t361 = (uint64_t)t360;
                    void * t362 = gm_f_fat_pnqciib(t359, t361);
                    uint32_t t363 = GM_LD(uint32_t, (((uint8_t *)&gm_l41) + 12));
                    uint64_t t364 = ((uintptr_t)t363) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t365;
                    GM_ST(void *, (uint8_t *)&t365, (void *)(((uint8_t *)t362 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t365 + 8, (uintptr_t)(t364));
                    gm_b16_8 t366 = GM_LD(gm_b16_8, ((uint8_t *)&t365));
                    gm_f_copy_from_f7j6p05(t358, t366);
                    goto gm_lb1;
                }
gm_lb20:;
            }
            {
                {
                    uint8_t t367 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t368 = (uint8_t)(t367 == ((uint8_t)39ULL));
                    if (!t368) {
                        goto gm_lb21;
                    }
                    uint32_t t369 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l44 = t369;
                    uint64_t t370 = GM_LD(uint64_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l45 = t370;
                    void * t371 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 16));
                    gm_l46 = t371;
                    void * t372 = gm_l3;
                    uint32_t t373 = gm_l44;
                    uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)t372) + (uintptr_t)t373 * 8));
                    gm_l47 = t374;
                    {
                        {
                            uint64_t t375 = gm_l47;
                            uint8_t t376 = (!(t375 == ((uint64_t)0ULL)));
                            if (!t376) {
                                goto gm_lb23;
                            }
                            uint64_t t377 = gm_l47;
                            uint64_t t378 = gm_l45;
                            if (t378 == 0) gm_trap("division by zero", gm_src7nelggmsos42, 163, 34);
                            uint64_t t379 = (uint64_t)(t377 % t378);
                            uint8_t t380 = (!(t379 == ((uint64_t)0ULL)));
                            if (!t380) {
                                goto gm_lb23;
                            }
                            {
                                void * t381 = gm_l0;
                                void * t382 = gm_l46;
                                gm_tl874t2atnlh3 t383 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t382) + 72));
                                uint64_t t384 = gm_l47;
                                uint64_t t385 = gm_l45;
                                gm_t2lqu8jsj511d t386;
                                GM_ST(uint64_t, ((uint8_t *)&t386 + 0), t384);
                                GM_ST(uint64_t, ((uint8_t *)&t386 + 8), t385);
                                gm_b16_8 t387 = gm_f_format_l7c15sv((void *)NULL, cx, NULL, t386);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t388 = GM_LD(gm_b16_8, ((uint8_t *)&t387));
                                gm_t76123gfet73g t389;
                                gm_f_trap_qh84l9d((void *)&t389, (void *)NULL, cx, NULL, t381, t383, t388);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t389);
                                goto gm_fdone;
                            }
                        }
gm_lb23:;
                    }
gm_lb22:;
                    goto gm_lb1;
                }
gm_lb21:;
                {
                    uint8_t t390 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t391 = (uint8_t)(t390 == ((uint8_t)53ULL));
                    if (!t391) {
                        goto gm_lb24;
                    }
                    uint32_t t392 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l48 = t392;
                    gm_t88rcucg1b7uk t393 = GM_LD(gm_t88rcucg1b7uk, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l49 = t393;
                    uint8_t t394 = GM_LD(uint8_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l50 = t394;
                    void * t395 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 16));
                    gm_l51 = t395;
                    uint8_t t396 = gm_l50;
                    uint8_t t397 = (uint8_t)!t396;
                    if (t397) {
                        void * t398 = gm_l0;
                        void * t399 = gm_l51;
                        gm_tl874t2atnlh3 t400 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t399) + 72));
                        gm_b16_8 t401;
                        GM_ST(void *, (uint8_t *)&t401, (void *)(gm_sd5r0412dj6fb));
                        GM_ST(uintptr_t, (uint8_t *)&t401 + 8, (uintptr_t)(14));
                        gm_t76123gfet73g t402;
                        gm_f_trap_qh84l9d((void *)&t402, (void *)NULL, cx, NULL, t398, t400, t401);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t402);
                        goto gm_fdone;
                    }
                    {
                        gm_trqfvmjtt4sij t403;
                        gm_f_list_uvfu1k1((void *)&t403, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l52 = t403;
                    }
                    {
                        void * t404 = gm_l0;
                        void * t405 = (void *)((uint8_t *)&F.l52);
                        void * t406 = gm_l0;
                        gm_t88rcucg1b7uk t407 = gm_l49;
                        gm_tgglga8ro3isc t408 = gm_f_res_types_pg7rvck(t406, GM_CONV(gm_csguankko4lmhd, t407));
                        gm_l104 = t408;
                        gm_t88rcucg1b7uk t409 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l104));
                        void * t410 = gm_l0;
                        gm_t88rcucg1b7uk t411 = gm_l49;
                        void * t412 = gm_l3;
                        uint32_t t413 = gm_l48;
                        uint64_t t414 = (uint64_t)t413;
                        void * t415 = gm_f_fat_pnqciib(t412, t414);
                        void * t416 = gm_l0;
                        gm_t88rcucg1b7uk t417 = gm_l49;
                        uint64_t t418 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t416, t417);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t419 = gm_f_us_cuv01fp(t418);
                        uint64_t t420 = ((uintptr_t)t419) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t421;
                        GM_ST(void *, (uint8_t *)&t421, (void *)(((uint8_t *)t415 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(t420));
                        gm_b16_8 t422 = gm_f_res_payload_pb2hcmh((void *)NULL, cx, NULL, t410, t411, t421);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_format_value_vmle7qr((void *)&gm_l105, (void *)NULL, cx, NULL, t404, t405, t409, t422, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t423 = (uint8_t)!((((uint8_t *)&gm_l105))[0] != 0);
                    if (t423) {
                    }
                    {
                        void * t424 = gm_l0;
                        void * t425 = gm_l51;
                        gm_tl874t2atnlh3 t426 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t425) + 72));
                        gm_b16_8 t427 = GM_LD(gm_b16_8, ((uint8_t *)&F.l52));
                        gm_tnpifv20irnph t428;
                        GM_ST(gm_b16_8, ((uint8_t *)&t428 + 0), t427);
                        gm_b16_8 t429 = gm_f_format_r6pm0oj((void *)NULL, cx, NULL, t428);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t430 = GM_LD(gm_b16_8, ((uint8_t *)&t429));
                        gm_t76123gfet73g t431;
                        gm_f_trap_qh84l9d((void *)&t431, (void *)NULL, cx, NULL, t424, t426, t430);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t431);
                        goto gm_fdone;
                    }
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t432 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t433 = (uint8_t)(t432 == ((uint8_t)58ULL));
                    if (!t433) {
                        goto gm_lb25;
                    }
                    uint32_t t434 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l53 = t434;
                    uint8_t t435 = GM_LD(uint8_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l54 = t435;
                    void * t436 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l55 = t436;
                    uint8_t t437 = gm_l54;
                    uint8_t t438 = (uint8_t)!t437;
                    if (t438) {
                        void * t439 = gm_l0;
                        void * t440 = gm_l55;
                        gm_tl874t2atnlh3 t441 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t440) + 72));
                        gm_b16_8 t442;
                        GM_ST(void *, (uint8_t *)&t442, (void *)(gm_spi8n2atkg603));
                        GM_ST(uintptr_t, (uint8_t *)&t442 + 8, (uintptr_t)(16));
                        gm_t76123gfet73g t443;
                        gm_f_trap_qh84l9d((void *)&t443, (void *)NULL, cx, NULL, t439, t441, t442);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t443);
                        goto gm_fdone;
                    }
                    {
                        void * t444 = gm_l0;
                        void * t445 = gm_l55;
                        gm_tl874t2atnlh3 t446 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t445) + 72));
                        void * t447 = gm_l3;
                        uint32_t t448 = gm_l53;
                        uint64_t t449 = (uint64_t)t448;
                        void * t450 = gm_f_fat_pnqciib(t447, t449);
                        void * t451 = gm_l0;
                        uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)t451) + 104));
                        uint64_t t453 = gm_f_us_cuv01fp(t452);
                        uint64_t r454; bool o455 = __builtin_mul_overflow(((uint64_t)2ULL), t453, &r454);
                        if (o455) gm_trap("integer overflow in `*`", gm_src7nelggmsos42, 173, 70);
                        uint64_t t456 = r454;
                        uint64_t t457 = ((uintptr_t)t456) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t458;
                        GM_ST(void *, (uint8_t *)&t458, (void *)(((uint8_t *)t450 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t458 + 8, (uintptr_t)(t457));
                        gm_b16_8 t459 = GM_LD(gm_b16_8, ((uint8_t *)&t458));
                        gm_f_read_string_ttuk4gr((void *)&gm_l106, (void *)NULL, cx, NULL, t444, t446, t459);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t460 = (uint8_t)!((((uint8_t *)&gm_l106))[0] != 0);
                    if (t460) {
                    } else {
                        gm_t76123gfet73g t461 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l106) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t461);
                        goto gm_fdone;
                    }
                    gm_b16_8 t462 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l106) + 8));
                    gm_l56 = t462;
                    gm_b16_8 t463 = gm_l56;
                    gm_b16_8 t464;
                    GM_ST(void *, (uint8_t *)&t464, (void *)(gm_spi8n2atkg603));
                    GM_ST(uintptr_t, (uint8_t *)&t464 + 8, (uintptr_t)(16));
                    uint8_t t465 = (gm_eq0iqiubfm7e(((uint8_t *)&t463), ((uint8_t *)&t464)));
                    if (t465) {
                        void * t466 = gm_l0;
                        void * t467 = gm_l55;
                        gm_tl874t2atnlh3 t468 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t467) + 72));
                        gm_b16_8 t469 = gm_l56;
                        gm_t76123gfet73g t470;
                        gm_f_trap_qh84l9d((void *)&t470, (void *)NULL, cx, NULL, t466, t468, t469);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t470);
                        goto gm_fdone;
                    }
                    {
                        void * t471 = gm_l0;
                        void * t472 = gm_l55;
                        gm_tl874t2atnlh3 t473 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t472) + 72));
                        gm_b16_8 t474 = gm_l56;
                        gm_tnpifv20irnph t475;
                        GM_ST(gm_b16_8, ((uint8_t *)&t475 + 0), t474);
                        gm_b16_8 t476 = gm_f_format_e1vik51((void *)NULL, cx, NULL, t475);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t477 = GM_LD(gm_b16_8, ((uint8_t *)&t476));
                        gm_t76123gfet73g t478;
                        gm_f_trap_qh84l9d((void *)&t478, (void *)NULL, cx, NULL, t471, t473, t477);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t478);
                        goto gm_fdone;
                    }
                }
gm_lb25:;
            }
            {
                {
                    uint8_t t479 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t480 = (uint8_t)(t479 == ((uint8_t)70ULL));
                    if (!t480) {
                        goto gm_lb26;
                    }
                    void * t481 = GM_LD(void *, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l57 = t481;
                    {
                        void * t482 = gm_l0;
                        void * t483 = gm_l57;
                        gm_tl874t2atnlh3 t484 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t483) + 72));
                        gm_b16_8 t485;
                        GM_ST(void *, (uint8_t *)&t485, (void *)(gm_sqnu8fg3ikbeg));
                        GM_ST(uintptr_t, (uint8_t *)&t485 + 8, (uintptr_t)(34));
                        gm_t76123gfet73g t486;
                        gm_f_trap_qh84l9d((void *)&t486, (void *)NULL, cx, NULL, t482, t484, t485);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t486);
                        goto gm_fdone;
                    }
                }
gm_lb26:;
                {
                    uint8_t t487 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t488 = (uint8_t)(t487 == ((uint8_t)64ULL));
                    if (!t488) {
                        goto gm_lb27;
                    }
                    uint32_t t489 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l58 = t489;
                    uint32_t t490 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l59 = t490;
                    void * t491 = gm_l3;
                    uint32_t t492 = gm_l58;
                    uint64_t t493 = (uint64_t)t492;
                    void * t494 = gm_f_fat_pnqciib(t491, t493);
                    uint32_t t495 = gm_l59;
                    uint64_t t496 = ((uintptr_t)t495) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t497;
                    GM_ST(void *, (uint8_t *)&t497, (void *)(((uint8_t *)t494 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t497 + 8, (uintptr_t)(t496));
                    gm_f_fill_abmf5g5(t497, ((uint8_t)0ULL));
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t498 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t499 = (uint8_t)(t498 == ((uint8_t)40ULL));
                    if (!t499) {
                        goto gm_lb28;
                    }
                    void * t500 = GM_LD(void *, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l60 = t500;
                    void * t501 = gm_l0;
                    uint32_t t502 = gm_l1;
                    void * t503 = gm_l3;
                    void * t504 = gm_l60;
                    gm_f_vm_gen_qp72g0e((void *)&gm_l107, (void *)NULL, cx, NULL, t501, t502, ((void *)0), t503, t504);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t505 = (uint8_t)!((((uint8_t *)&gm_l107))[0] != 0);
                    if (t505) {
                    } else {
                        gm_t76123gfet73g t506 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l107) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t506);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    uint8_t t507 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t508 = (uint8_t)(t507 == ((uint8_t)50ULL));
                    if (!t508) {
                        goto gm_lb29;
                    }
                    memmove(((uint8_t *)&gm_l61), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 24);
                    void * t509 = gm_l3;
                    uint32_t t510 = GM_LD(uint32_t, ((uint8_t *)&gm_l61));
                    uint64_t t511 = GM_LD(uint64_t, (((uint8_t *)t509) + (uintptr_t)t510 * 8));
                    gm_l62 = t511;
                    void * t512 = gm_l3;
                    uint32_t t513 = GM_LD(uint32_t, (((uint8_t *)&gm_l61) + 4));
                    uint64_t t514 = GM_LD(uint64_t, (((uint8_t *)t512) + (uintptr_t)t513 * 8));
                    gm_l63 = t514;
                    uint8_t t515 = GM_LD(uint8_t, (((uint8_t *)&gm_l61) + 12));
                    if (t515) {
                        uint64_t t516 = gm_l63;
                        uint64_t r517; bool o518 = __builtin_add_overflow(t516, ((uint64_t)1ULL), &r517);
                        uint64_t t519 = o518 ? (1 ? ((uint64_t)18446744073709551615ULL) : ((uint64_t)0ULL)) : r517;
                        gm_l63 = t519;
                    }
                    uint64_t t520 = gm_l62;
                    uint64_t t521 = gm_l63;
                    uint8_t t522 = (t520 > t521);
                    if (t522) {
                        gm_l108 = ((uint8_t)1);
                    } else {
                        uint32_t t523 = GM_LD(uint32_t, (((uint8_t *)&gm_l61) + 8));
                        uint8_t t524 = (!(t523 == ((uint32_t)4294967295ULL)));
                        if (t524) {
                            uint64_t t525 = gm_l63;
                            void * t526 = gm_l3;
                            uint32_t t527 = GM_LD(uint32_t, (((uint8_t *)&gm_l61) + 8));
                            uint64_t t528 = GM_LD(uint64_t, (((uint8_t *)t526) + (uintptr_t)t527 * 8));
                            uint8_t t529 = (t525 > t528);
                            gm_l109 = t529;
                        } else {
                            gm_l109 = ((uint8_t)0);
                        }
                        uint8_t t530 = gm_l109;
                        gm_l108 = t530;
                    }
                    uint8_t t531 = gm_l108;
                    if (t531) {
                        void * t532 = gm_l0;
                        void * t533 = GM_LD(void *, (((uint8_t *)&gm_l61) + 16));
                        uint64_t t534 = gm_l62;
                        uint64_t t535 = gm_l63;
                        uint32_t t536 = GM_LD(uint32_t, (((uint8_t *)&gm_l61) + 8));
                        uint8_t t537 = (!(t536 == ((uint32_t)4294967295ULL)));
                        if (t537) {
                            void * t538 = gm_l3;
                            uint32_t t539 = GM_LD(uint32_t, (((uint8_t *)&gm_l61) + 8));
                            uint64_t t540 = GM_LD(uint64_t, (((uint8_t *)t538) + (uintptr_t)t539 * 8));
                            gm_tf5srh4mp4b3i t541;
                            GM_ST(uint8_t, (uint8_t *)&t541 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t541 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t541 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t541), t540);
                            ((uint8_t *)&t541)[8] = 1;
                            gm_l110 = t541;
                        } else {
                            gm_tf5srh4mp4b3i t542;
                            memset(&t542, 0, sizeof t542);
                            gm_l110 = t542;
                        }
                        gm_tf5srh4mp4b3i t543 = gm_l110;
                        gm_t76123gfet73g t544;
                        gm_f_slice_trap_mi62rj9((void *)&t544, (void *)NULL, cx, NULL, t532, t533, t534, t535, t543);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t544);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb29:;
            }
            {
                {
                    uint8_t t545 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t546 = (uint8_t)(t545 == ((uint8_t)45ULL));
                    if (!t546) {
                        goto gm_lb30;
                    }
                    uint32_t t547 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l64 = t547;
                    uint32_t t548 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l65 = t548;
                    uint32_t t549 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l66 = t549;
                    uint32_t t550 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 12));
                    gm_l67 = t550;
                    void * t551 = gm_l3;
                    uint32_t t552 = gm_l64;
                    uint64_t t553 = (uint64_t)t552;
                    void * t554 = gm_f_fat_pnqciib(t551, t553);
                    uint32_t t555 = gm_l67;
                    uint64_t t556 = ((uintptr_t)t555) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t557;
                    GM_ST(void *, (uint8_t *)&t557, (void *)(((uint8_t *)t554 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t557 + 8, (uintptr_t)(t556));
                    void * t558 = gm_l3;
                    uint32_t t559 = gm_l65;
                    uint32_t t560 = gm_l66;
                    uint32_t t561 = gm_l67;
                    gm_b16_8 t562 = gm_f_slot_d_q5v1jqa(t558, t559, t560, t561);
                    gm_b16_8 t563 = GM_LD(gm_b16_8, ((uint8_t *)&t562));
                    gm_f_copy_from_f7j6p05(t557, t563);
                    goto gm_lb1;
                }
gm_lb30:;
                {
                    uint8_t t564 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t565 = (uint8_t)(t564 == ((uint8_t)46ULL));
                    if (!t565) {
                        goto gm_lb31;
                    }
                    uint32_t t566 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l68 = t566;
                    uint32_t t567 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l69 = t567;
                    uint32_t t568 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l70 = t568;
                    uint32_t t569 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 12));
                    gm_l71 = t569;
                    void * t570 = gm_l3;
                    uint32_t t571 = gm_l68;
                    uint32_t t572 = gm_l69;
                    uint32_t t573 = gm_l71;
                    gm_b16_8 t574 = gm_f_slot_d_q5v1jqa(t570, t571, t572, t573);
                    void * t575 = gm_l3;
                    uint32_t t576 = gm_l70;
                    uint64_t t577 = (uint64_t)t576;
                    void * t578 = gm_f_fat_pnqciib(t575, t577);
                    uint32_t t579 = gm_l71;
                    uint64_t t580 = ((uintptr_t)t579) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t581;
                    GM_ST(void *, (uint8_t *)&t581, (void *)(((uint8_t *)t578 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t581 + 8, (uintptr_t)(t580));
                    gm_b16_8 t582 = GM_LD(gm_b16_8, ((uint8_t *)&t581));
                    gm_f_copy_from_f7j6p05(t574, t582);
                    goto gm_lb1;
                }
gm_lb31:;
                {
                    uint8_t t583 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t584 = (uint8_t)(t583 == ((uint8_t)47ULL));
                    if (!t584) {
                        goto gm_lb32;
                    }
                    {
                        memmove(((uint8_t *)&gm_l72), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t585 = gm_l0;
                        void * t586 = gm_l2;
                        void * t587 = gm_l3;
                        uint32_t t588 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 4));
                        void * t589 = GM_LD(void *, (((uint8_t *)&gm_l72) + 24));
                        gm_f_gen_up_6h27fuu((void *)&gm_l111, (void *)NULL, cx, NULL, t585, t586, t587, t588, t589);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t590 = (uint8_t)!((((uint8_t *)&gm_l111))[0] != 0);
                    if (t590) {
                    } else {
                        gm_t76123gfet73g t591 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l111) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t591);
                        goto gm_fdone;
                    }
                    void * t592 = GM_LD(void *, (((uint8_t *)&gm_l111) + 8));
                    gm_l73 = t592;
                    uint32_t t593 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 12));
                    uint32_t t594 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 16));
                    uint8_t t595 = ((t594 == ((uint32_t)4294967295ULL)));
                    if (t595) {
                        gm_l112 = ((uint32_t)0ULL);
                    } else {
                        void * t596 = gm_l3;
                        uint32_t t597 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 16));
                        uint64_t t598 = GM_LD(uint64_t, (((uint8_t *)t596) + (uintptr_t)t597 * 8));
                        if (!((uint64_t)(t598) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nelggmsos42, 190, 56);
                        uint32_t t599 = (uint32_t)t598;
                        gm_l112 = t599;
                    }
                    uint32_t t600 = gm_l112;
                    uint32_t r601; bool o602 = __builtin_add_overflow(t593, t600, &r601);
                    if (o602) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 190, 20);
                    uint32_t t603 = r601;
                    gm_l74 = t603;
                    {
                        void * t604 = gm_l0;
                        void * t605 = gm_l73;
                        uint32_t t606 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 8));
                        uint32_t t607 = gm_l74;
                        void * t608 = gm_l3;
                        uint32_t t609 = GM_LD(uint32_t, ((uint8_t *)&gm_l72));
                        uint64_t t610 = (uint64_t)t609;
                        void * t611 = gm_f_fat_pnqciib(t608, t610);
                        uint32_t t612 = GM_LD(uint32_t, (((uint8_t *)&gm_l72) + 20));
                        uint64_t t613 = ((uintptr_t)t612) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t614;
                        GM_ST(void *, (uint8_t *)&t614, (void *)(((uint8_t *)t611 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t614 + 8, (uintptr_t)(t613));
                        void * t615 = GM_LD(void *, (((uint8_t *)&gm_l72) + 24));
                        gm_f_up_get_n03r5d3((void *)&gm_l113, (void *)NULL, cx, NULL, t604, t605, t606, t607, t614, t615);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t616 = (uint8_t)!((((uint8_t *)&gm_l113))[0] != 0);
                    if (t616) {
                    } else {
                        gm_t76123gfet73g t617 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l113) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t617);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb32:;
            }
            {
                {
                    uint8_t t618 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t619 = (uint8_t)(t618 == ((uint8_t)48ULL));
                    if (!t619) {
                        goto gm_lb33;
                    }
                    {
                        memmove(((uint8_t *)&gm_l75), ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8), 32);
                    }
                    {
                        void * t620 = gm_l0;
                        void * t621 = gm_l2;
                        void * t622 = gm_l3;
                        uint32_t t623 = GM_LD(uint32_t, ((uint8_t *)&gm_l75));
                        void * t624 = GM_LD(void *, (((uint8_t *)&gm_l75) + 24));
                        gm_f_gen_up_6h27fuu((void *)&gm_l114, (void *)NULL, cx, NULL, t620, t621, t622, t623, t624);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t625 = (uint8_t)!((((uint8_t *)&gm_l114))[0] != 0);
                    if (t625) {
                    } else {
                        gm_t76123gfet73g t626 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l114) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t626);
                        goto gm_fdone;
                    }
                    void * t627 = GM_LD(void *, (((uint8_t *)&gm_l114) + 8));
                    gm_l76 = t627;
                    uint32_t t628 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 8));
                    uint32_t t629 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                    uint8_t t630 = ((t629 == ((uint32_t)4294967295ULL)));
                    if (t630) {
                        gm_l115 = ((uint32_t)0ULL);
                    } else {
                        void * t631 = gm_l3;
                        uint32_t t632 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 12));
                        uint64_t t633 = GM_LD(uint64_t, (((uint8_t *)t631) + (uintptr_t)t632 * 8));
                        if (!((uint64_t)(t633) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nelggmsos42, 195, 56);
                        uint32_t t634 = (uint32_t)t633;
                        gm_l115 = t634;
                    }
                    uint32_t t635 = gm_l115;
                    uint32_t r636; bool o637 = __builtin_add_overflow(t628, t635, &r636);
                    if (o637) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 195, 20);
                    uint32_t t638 = r636;
                    gm_l77 = t638;
                    {
                        void * t639 = gm_l0;
                        void * t640 = gm_l76;
                        uint32_t t641 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 4));
                        uint32_t t642 = gm_l77;
                        void * t643 = gm_l3;
                        uint32_t t644 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 20));
                        uint64_t t645 = (uint64_t)t644;
                        void * t646 = gm_f_fat_pnqciib(t643, t645);
                        uint32_t t647 = GM_LD(uint32_t, (((uint8_t *)&gm_l75) + 16));
                        uint64_t t648 = ((uintptr_t)t647) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t649;
                        GM_ST(void *, (uint8_t *)&t649, (void *)(((uint8_t *)t646 + (uintptr_t)((uint64_t)0ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t649 + 8, (uintptr_t)(t648));
                        gm_b16_8 t650 = GM_LD(gm_b16_8, ((uint8_t *)&t649));
                        void * t651 = GM_LD(void *, (((uint8_t *)&gm_l75) + 24));
                        gm_f_up_put_9i85d76((void *)&gm_l116, (void *)NULL, cx, NULL, t639, t640, t641, t642, t650, t651);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t652 = (uint8_t)!((((uint8_t *)&gm_l116))[0] != 0);
                    if (t652) {
                    } else {
                        gm_t76123gfet73g t653 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l116) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t653);
                        goto gm_fdone;
                    }
                    goto gm_lb1;
                }
gm_lb33:;
                {
                    uint8_t t654 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t655 = (uint8_t)(t654 == ((uint8_t)49ULL));
                    if (!t655) {
                        goto gm_lb34;
                    }
                    uint32_t t656 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l78 = t656;
                    uint32_t t657 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l79 = t657;
                    uint32_t t658 = GM_LD(uint32_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l80 = t658;
                    void * t659 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 16));
                    gm_l81 = t659;
                    {
                        void * t660 = gm_l0;
                        void * t661 = gm_l2;
                        void * t662 = gm_l3;
                        uint32_t t663 = gm_l79;
                        void * t664 = gm_l81;
                        gm_f_gen_up_6h27fuu((void *)&gm_l117, (void *)NULL, cx, NULL, t660, t661, t662, t663, t664);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t665 = (uint8_t)!((((uint8_t *)&gm_l117))[0] != 0);
                    if (t665) {
                    } else {
                        gm_t76123gfet73g t666 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l117) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t666);
                        goto gm_fdone;
                    }
                    void * t667 = GM_LD(void *, (((uint8_t *)&gm_l117) + 8));
                    gm_l82 = t667;
                    {
                        void * t668 = gm_l3;
                        uint32_t t669 = gm_l78;
                        void * t670 = gm_l0;
                        void * t671 = gm_l81;
                        gm_tl874t2atnlh3 t672 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t671) + 72));
                        void * t673 = gm_l82;
                        uint32_t t674 = gm_l80;
                        gm_f_local_addr_o51qq3k((void *)&gm_l118, (void *)NULL, cx, NULL, t670, t672, t673, t674);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t675 = (uint8_t)!((((uint8_t *)&gm_l118))[0] != 0);
                        if (t675) {
                        } else {
                            gm_t76123gfet73g t676 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l118) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t676);
                            goto gm_fdone;
                        }
                        uint64_t t677 = GM_LD(uint64_t, (((uint8_t *)&gm_l118) + 8));
                        GM_ST(uint64_t, (((uint8_t *)t668) + (uintptr_t)t669 * 8), t677);
                    }
                    goto gm_lb1;
                }
gm_lb34:;
            }
            {
                {
                    uint8_t t678 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t679 = (uint8_t)(t678 == ((uint8_t)51ULL));
                    if (!t679) {
                        goto gm_lb35;
                    }
                    uint32_t t680 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l83 = t680;
                    uint64_t t681 = GM_LD(uint64_t, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 8));
                    gm_l84 = t681;
                    void * t682 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 16));
                    gm_l85 = t682;
                    void * t683 = gm_l3;
                    uint32_t t684 = gm_l83;
                    void * t685 = gm_l0;
                    void * t686 = gm_l85;
                    gm_tl874t2atnlh3 t687 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t686) + 72));
                    uint64_t t688 = gm_l84;
                    gm_f_global_addr_9an4270((void *)&gm_l119, (void *)NULL, cx, NULL, t685, t687, t688);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t689 = (uint8_t)!((((uint8_t *)&gm_l119))[0] != 0);
                    if (t689) {
                    } else {
                        gm_t76123gfet73g t690 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l119) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t690);
                        goto gm_fdone;
                    }
                    uint64_t t691 = GM_LD(uint64_t, (((uint8_t *)&gm_l119) + 8));
                    GM_ST(uint64_t, (((uint8_t *)t683) + (uintptr_t)t684 * 8), t691);
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t692 = GM_LD(uint8_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 0));
                    uint8_t t693 = (uint8_t)(t692 == ((uint8_t)52ULL));
                    if (!t693) {
                        goto gm_lb36;
                    }
                    uint32_t t694 = GM_LD(uint32_t, ((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8));
                    gm_l86 = t694;
                    gm_tl874t2atnlh3 t695 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 4));
                    gm_l87 = t695;
                    void * t696 = GM_LD(void *, (((((uint8_t *)t40) + (uintptr_t)t41 * 56) + 8) + 16));
                    gm_l88 = t696;
                    void * t697 = gm_l3;
                    uint32_t t698 = gm_l86;
                    void * t699 = gm_l0;
                    gm_tl874t2atnlh3 t700 = gm_l87;
                    void * t701 = gm_l88;
                    gm_t88rcucg1b7uk t702 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t701) + 56));
                    void * t703 = gm_l88;
                    gm_tl874t2atnlh3 t704 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t703) + 72));
                    gm_f_const_addr_heqn3dl((void *)&gm_l120, (void *)NULL, cx, NULL, t699, t700, t702, t704);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t705 = (uint8_t)!((((uint8_t *)&gm_l120))[0] != 0);
                    if (t705) {
                    } else {
                        gm_t76123gfet73g t706 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l120) + 8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t706);
                        goto gm_fdone;
                    }
                    uint64_t t707 = GM_LD(uint64_t, (((uint8_t *)&gm_l120) + 8));
                    GM_ST(uint64_t, (((uint8_t *)t697) + (uintptr_t)t698 * 8), t707);
                    goto gm_lb1;
                }
gm_lb36:;
                {
                    goto gm_lb1;
                }
gm_lb37:;
                gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 119, 5);
            }
        }
gm_lb1:;
    }
    {
        uint64_t t708 = gm_l4;
        uint64_t r709; bool o710 = __builtin_add_overflow(t708, ((uint64_t)1ULL), &r709);
        if (o710) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 206, 5);
        uint64_t t711 = r709;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t711);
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
__attribute__((aligned(4))) void gm_f_vm_invoke_lblrnek(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, void * a3, uint32_t a4, const void * a5, uint8_t a6, const void * a7, gm_b16_8 a8, gm_tj2m9dbh1ekv6 a9, void * a10, void * a11, gm_b16_8 a12) {
    struct gm_fr_vm_invoke_lblrnek F;
    void * gm_l0; /* m */
    void * gm_l1; /* caller */
    uint32_t gm_l2; /* f */
    void * gm_l3; /* env */
    uint32_t gm_l4; /* cx */
    gm_t5lf9i3n1r3co gm_l5; /* installing */
    uint8_t gm_l6; /* is_clause_lit */
    gm_th2lqbo77pvsc gm_l7; /* self_ */
    gm_b16_8 gm_l8; /* args */
    gm_tj2m9dbh1ekv6 gm_l9; /* dst */
    void * gm_l10; /* n */
    void * gm_l11; /* regs */
    gm_b16_8 gm_l12; /* ret */
    void * gm_l13; /* info */
    uint64_t gm_l14; /* first */
    gm_t2lqu8jsj511d gm_l15; /* mk */
    gm_b16_8 gm_l16; /* store */
    gm_b16_8 gm_l17; /* v */
    uint64_t gm_l18; /* off */
    gm_t2doi72kmmlil gm_l19; /* b */
    uint8_t gm_l20; /* direct */
    gm_b16_8 gm_l21; /* d */
    gm_tcfa6l7reoosn gm_l22; /* res */
    uint32_t gm_l23; /* r */
    GM_STACK_CHECK(&F, 1459u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    memcpy(&gm_l5, a5, sizeof gm_l5);
    gm_l6 = a6;
    memcpy(&gm_l7, a7, sizeof gm_l7);
    gm_l8 = a8;
    gm_l9 = a9;
    gm_l10 = a10;
    gm_l11 = a11;
    gm_l12 = a12;
    uint8_t gm_l24;
    uint8_t gm_l25;
    void * t12 = gm_l0;
    uint32_t t13 = gm_l2;
    void * t14 = gm_f_fn_info_hocist4((void *)NULL, cx, NULL, t12, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t14;
    void * t15 = gm_l13;
    {
        {
            uint8_t t16 = (uint8_t)(GM_LD(void *, (((uint8_t *)t15) + 48)) != 0);
            if (t16) {
                goto gm_lb2;
            }
            gm_l24 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l24 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 652, 8);
    }
gm_lb1:;
    uint8_t t17 = gm_l24;
    if (t17) {
        void * t18 = gm_l0;
        void * t19 = gm_l10;
        gm_tl874t2atnlh3 t20 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t19) + 72));
        uint32_t t21 = gm_l2;
        gm_f_call_missing_5ejgl53((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t18, t20, t21);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        {
            uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (t22) {
                goto gm_lb5;
            }
            gm_l25 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l25 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 653, 23);
    }
gm_lb4:;
    uint8_t t23 = gm_l25;
    if (t23) {
        gm_l14 = ((uint64_t)0ULL);
    } else {
        gm_l14 = ((uint64_t)1ULL);
    }
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    uint64_t t25 = gm_l14;
    uint64_t r26; bool o27 = __builtin_add_overflow(t24, t25, &r26);
    if (o27) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 654, 8);
    uint64_t t28 = r26;
    void * t29 = gm_l13;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 8));
    uint8_t t31 = (!(t28 == t30));
    if (t31) {
        void * t32 = gm_l0;
        void * t33 = gm_l10;
        gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t33) + 72));
        void * t35 = gm_l0;
        uint32_t t36 = gm_l2;
        void * t37 = gm_f_func_ene90ss((void *)NULL, cx, NULL, t35, t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
        uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        uint64_t t40 = gm_l14;
        uint64_t r41; bool o42 = __builtin_add_overflow(t39, t40, &r41);
        if (o42) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 654, 162);
        uint64_t t43 = r41;
        void * t44 = gm_l13;
        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t44) + 8));
        gm_tgbgti82mf879 t46;
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t38);
        GM_ST(uint64_t, ((uint8_t *)&t46 + 16), t43);
        GM_ST(uint64_t, ((uint8_t *)&t46 + 24), t45);
        gm_b16_8 t47 = gm_f_format_5mel2nn((void *)NULL, cx, NULL, &t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t48 = GM_LD(gm_b16_8, ((uint8_t *)&t47));
        gm_t76123gfet73g t49;
        gm_f_trap_qh84l9d((void *)&t49, (void *)NULL, cx, NULL, t32, t34, t48);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t49);
        goto gm_fdone;
    }
    void * t50 = gm_l13;
    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 136));
    uint8_t t52 = (t51 > ((uint64_t)1073741824ULL));
    if (t52) {
        void * t53 = gm_l0;
        void * t54 = gm_l10;
        gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 72));
        void * t56 = gm_l0;
        uint32_t t57 = gm_l2;
        void * t58 = gm_f_func_ene90ss((void *)NULL, cx, NULL, t56, t57);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)t58));
        void * t60 = gm_l13;
        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)t60) + 136));
        gm_t3877pk7lv748 t62;
        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t59);
        GM_ST(uint64_t, ((uint8_t *)&t62 + 16), t61);
        gm_b16_8 t63 = gm_f_format_jr8ev5r((void *)NULL, cx, NULL, &t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
        gm_t76123gfet73g t65;
        gm_f_trap_qh84l9d((void *)&t65, (void *)NULL, cx, NULL, t53, t55, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t65);
        goto gm_fdone;
    }
    void * t66 = gm_l0;
    gm_t2lqu8jsj511d t67 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t66));
    gm_l15 = t67;
    void * t68 = gm_l0;
    void * t69 = gm_l13;
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 56));
    gm_b16_8 t71 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t68, t70);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t71;
    {
        {
            uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t72) {
                goto gm_lb8;
            }
            gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l17 = t73;
            void * t74 = gm_l13;
            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 64));
            uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t74) + 64) + 8));
            void * t77 = gm_l13;
            void * t78 = GM_LD(void *, ((uint8_t *)t77));
            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t77) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t79)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t79, gm_src7nelggmsos42, 659, 35);
            uint32_t t80 = GM_LD(uint32_t, (((uint8_t *)t78) + (uintptr_t)((uint64_t)0ULL) * 4));
            uint64_t t81 = (uint64_t)t80;
            uint64_t t82 = gm_f_us_cuv01fp(t81);
            if ((uintptr_t)t82 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t82, t76, gm_src7nelggmsos42, 659, 19);
            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t75) + (uintptr_t)t82 * 8));
            uint64_t t84 = gm_f_us_cuv01fp(t83);
            gm_l18 = t84;
            void * t85 = GM_LD(void *, ((uint8_t *)&gm_l16));
            uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
            uint64_t t87 = gm_l18;
            uint64_t t88 = gm_l18;
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
            uint64_t r90; bool o91 = __builtin_add_overflow(t88, t89, &r90);
            if (o91) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 660, 20);
            uint64_t t92 = r90;
            uint64_t t93 = (uintptr_t)t87;
            uint64_t t94 = (uintptr_t)t92;
            if (t93 > t94 || t94 > (uintptr_t)t86) gm_trap_slice(t93, t94, t86, gm_src7nelggmsos42, 660, 9);
            uint64_t t95 = ((uintptr_t)t92) - (uintptr_t)t87;
            gm_b16_8 t96;
            GM_ST(void *, (uint8_t *)&t96, (void *)(((uint8_t *)t85 + (uintptr_t)t87 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(t95));
            gm_b16_8 t97 = gm_l17;
            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
            gm_f_copy_from_f7j6p05(t96, t98);
            goto gm_lb7;
        }
gm_lb8:;
    }
gm_lb7:;
    void * t99 = gm_l0;
    void * t100 = gm_l13;
    uint64_t t101 = gm_l14;
    gm_b16_8 t102 = gm_l8;
    void * t103 = gm_l11;
    gm_b16_8 t104 = gm_l16;
    gm_f_vm_put_args_80mc3gd(t99, t100, t101, t102, t103, t104);
    gm_t2doi72kmmlil t105;
    GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t105 + 1), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t105 + 2), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t105 + 3), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t105 + 4), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t105 + 5), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t105 + 6), ((uint8_t)0ULL));
    GM_ST(uint8_t, ((uint8_t *)&t105 + 7), ((uint8_t)0ULL));
    gm_l19 = t105;
    void * t106 = gm_l0;
    void * t107 = gm_l1;
    gm_tj2m9dbh1ekv6 t108 = gm_l9;
    void * t109 = gm_l11;
    uint8_t t110 = gm_f_vm_direct_ohkr6nl(t106, t107, t108, t109);
    gm_l20 = t110;
    void * t111 = gm_l0;
    gm_tj2m9dbh1ekv6 t112 = gm_l9;
    uint8_t t113 = gm_l20;
    void * t114 = gm_l10;
    void * t115 = gm_l11;
    gm_b16_8 t116 = gm_l12;
    void * t117 = (void *)((uint8_t *)&gm_l19);
    uint64_t t118 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t119;
    GM_ST(void *, (uint8_t *)&t119, (void *)(((uint8_t *)t117 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t119 + 8, (uintptr_t)(t118));
    gm_b16_8 t120 = gm_f_vm_dest_oijke4d((void *)NULL, cx, NULL, t111, t112, t113, t114, t115, t116, t119);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l21 = t120;
    {
        void * t121 = gm_l0;
        void * t122 = gm_l10;
        gm_tl874t2atnlh3 t123 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t122) + 72));
        uint32_t t124 = gm_l2;
        void * t125 = gm_l13;
        gm_b16_8 t126 = gm_l16;
        void * t127 = gm_l3;
        uint32_t t128 = gm_l4;
        uint8_t t129 = gm_l6;
        gm_b16_8 t130 = gm_l21;
        gm_t5lf9i3n1r3co t131 = GM_LD(gm_t5lf9i3n1r3co, ((uint8_t *)&gm_l5));
        gm_f_enter_maqkh2o((void *)&gm_l22, (void *)NULL, cx, NULL, t121, t123, t124, t125, t126, t127, t128, &t131, t129, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t132 = gm_l0;
    gm_t2lqu8jsj511d t133 = gm_l15;
    gm_f_release_jn5kqdi(t132, GM_CONV(gm_csc7lc6jlkqkuq, t133));
    uint8_t t134 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
    if (t134) {
    } else {
        gm_t76123gfet73g t135 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l22) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t135);
        goto gm_fdone;
    }
    {
        {
            uint8_t t136 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t137 = (uint8_t)(t136 == ((uint8_t)1ULL));
            if (!t137) {
                goto gm_lb10;
            }
            uint32_t t138 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 4));
            gm_l23 = t138;
            uint8_t t139 = gm_l20;
            uint8_t t140 = (uint8_t)!t139;
            if (!t140) {
                goto gm_lb10;
            }
            void * t141 = gm_l11;
            uint32_t t142 = gm_l23;
            void * t143 = gm_l0;
            gm_b16_8 t144 = gm_l21;
            gm_b16_8 t145 = GM_LD(gm_b16_8, ((uint8_t *)&t144));
            uint64_t t146 = gm_f_rd_word_8flcq6o(t143, t145);
            GM_ST(uint64_t, (((uint8_t *)t141) + (uintptr_t)t142 * 8), t146);
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_vm_local_at_onhr3gn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, void * a6) {
    struct gm_fr_vm_local_at_onhr3gn F;
    void * gm_l0; /* m */
    void * gm_l1; /* fr */
    uint32_t gm_l2; /* l */
    uint64_t gm_l3; /* rel */
    uint32_t gm_l4; /* size */
    uint32_t gm_l5; /* align */
    void * gm_l6; /* n */
    uint64_t gm_l7; /* addr */
    GM_STACK_CHECK(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_t833u93mr4iob gm_l8;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l6;
        gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 72));
        void * t5 = gm_l1;
        uint32_t t6 = gm_l2;
        gm_f_local_addr_o51qq3k((void *)&gm_l8, (void *)NULL, cx, NULL, t2, t4, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
    if (t7) {
    } else {
        gm_t76123gfet73g t8 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l8) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
    gm_l7 = t9;
    {
        void * t10 = gm_l0;
        void * t11 = gm_l6;
        gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 72));
        uint64_t t13 = gm_l7;
        uint64_t t14 = gm_l3;
        uint64_t r15; bool o16 = __builtin_add_overflow(t13, t14, &r15);
        if (o16) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 700, 25);
        uint64_t t17 = r15;
        uint32_t t18 = gm_l5;
        uint64_t t19 = (uint64_t)t18;
        uint32_t t20 = gm_l4;
        uint64_t t21 = (uint64_t)t20;
        gm_f_load_word_ud3iuha((void *)&(*(gm_t833u93mr4iob *)gm_out), (void *)NULL, cx, NULL, t10, t12, t17, t19, t21);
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
__attribute__((aligned(4))) void gm_f_vm_perform_s5bnoeo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, gm_b16_8 a3, gm_tj2m9dbh1ekv6 a4, void * a5, void * a6, gm_b16_8 a7) {
    struct gm_fr_vm_perform_s5bnoeo F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* cx */
    void * gm_l2; /* caller */
    gm_b16_8 gm_l3; /* args */
    gm_tj2m9dbh1ekv6 gm_l4; /* dst */
    void * gm_l5; /* n */
    void * gm_l6; /* regs */
    gm_b16_8 gm_l7; /* ret */
    uint32_t gm_l10; /* k */
    void * gm_l11; /* node */
    gm_t5lf9i3n1r3co gm_l12; /* installing */
    void * gm_l13; /* fr */
    uint32_t gm_l14; /* h */
    void * gm_l15; /* env */
    uint32_t gm_l16; /* lcx */
    gm_b16_8 gm_l17; /* decls */
    gm_b16_8 gm_l18; /* value */
    uint32_t gm_l19; /* outer */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* d */
    void * gm_l23; /* info */
    gm_t2lqu8jsj511d gm_l24; /* mk */
    uint64_t gm_l25; /* base */
    uint64_t gm_l26; /* i */
    uint32_t gm_l27; /* r */
    gm_b16_8 gm_l28; /* b */
    uint32_t gm_l29; /* at */
    uint32_t gm_l30; /* size */
    gm_t2doi72kmmlil gm_l31; /* b */
    uint32_t gm_l32; /* at */
    gm_b16_8 gm_l33; /* d */
    gm_tcfa6l7reoosn gm_l34; /* res */
    uint32_t gm_l35; /* r */
    GM_STACK_CHECK(&F, 2310u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    uint8_t gm_l36;
    gm_b16_8 gm_l37;
    {
        void * t29 = gm_l5;
        {
            {
                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t29) + 0));
                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)2ULL));
                if (!t31) {
                    goto gm_lb2;
                }
                {
                    memmove(((uint8_t *)&F.l8), (((uint8_t *)t29) + 8), 48);
                }
                {
                    memmove(((uint8_t *)&F.l9), ((uint8_t *)&F.l8), 48);
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                void * t32 = gm_l0;
                void * t33 = gm_l5;
                gm_tl874t2atnlh3 t34 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t33) + 72));
                gm_b16_8 t35;
                GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sg0tidc1tpl0e));
                GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(32));
                gm_t76123gfet73g t36;
                gm_f_trap_qh84l9d((void *)&t36, (void *)NULL, cx, NULL, t32, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t36);
                goto gm_fdone;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 546, 10);
        }
gm_lb1:;
        void * t37 = gm_l0;
        uint32_t t38 = gm_l1;
        void * t39 = (void *)((uint8_t *)&F.l9);
        uint32_t t40 = gm_f_find_ctx_1elkgc2(t37, t38, t39);
        gm_l10 = t40;
        uint32_t t41 = gm_l10;
        uint8_t t42 = ((t41 == ((uint32_t)0ULL)));
        if (t42) {
            void * t43 = gm_l0;
            void * t44 = gm_l5;
            gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 72));
            void * t46 = gm_l0;
            void * t47 = GM_LD(void *, (((uint8_t *)t46) + 8));
            void * t48 = (void *)(((uint8_t *)t47) + 8);
            uint32_t t49 = GM_LD(uint32_t, ((uint8_t *)&F.l9));
            gm_b16_8 t50 = gm_f_effect_name_prpp0ip(t48, t49);
            gm_tnpifv20irnph t51;
            GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t50);
            gm_b16_8 t52 = gm_f_format_ms0imbl((void *)NULL, cx, NULL, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
            gm_t76123gfet73g t54;
            gm_f_trap_qh84l9d((void *)&t54, (void *)NULL, cx, NULL, t43, t45, t53);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t54);
            goto gm_fdone;
        }
        void * t55 = gm_l0;
        void * t56 = GM_LD(void *, ((uint8_t *)t55));
        uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&F.l9));
        uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 24));
        uint8_t t59 = gm_f_is_ctl_j1i86ke(t56, t57, t58);
        uint8_t t60 = (uint8_t)!t59;
        if (t60) {
            void * t61 = gm_l0;
            void * t62 = GM_LD(void *, (((uint8_t *)t61) + 520));
            uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 520) + 8));
            uint32_t t64 = gm_l10;
            uint64_t t65 = (uint64_t)t64;
            uint64_t t66 = gm_f_us_cuv01fp(t65);
            if ((uintptr_t)t66 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t66, t63, gm_src7nelggmsos42, 553, 18);
            void * t67 = (void *)(((uint8_t *)t62) + (uintptr_t)t66 * 112);
            gm_l11 = t67;
            memset(&gm_l12, 0, sizeof gm_l12);
            {
                {
                    void * t68 = gm_l11;
                    uint8_t t69 = (uint8_t)(GM_LD(void *, (((uint8_t *)t68) + 96)) != 0);
                    if (!t69) {
                        goto gm_lb5;
                    }
                    void * t70 = GM_LD(void *, (((uint8_t *)t68) + 96));
                    gm_l13 = t70;
                    void * t71 = gm_l13;
                    void * t72 = gm_l11;
                    uint32_t t73 = GM_LD(uint32_t, (((uint8_t *)t72) + 88));
                    gm_tbl8il92l97ut t74;
                    GM_ST(uint32_t, (uint8_t *)&t74 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t74 + 0), t71);
                    GM_ST(uint32_t, ((uint8_t *)&t74 + 8), t73);
                    GM_ST(uint8_t, (uint8_t *)&gm_l12 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l12 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l12 + 20, 0);
                    GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&gm_l12), t74);
                    ((uint8_t *)&gm_l12)[16] = 1;
                    goto gm_lb4;
                }
gm_lb5:;
            }
gm_lb4:;
            void * t75 = gm_l11;
            {
                {
                    uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t75) + 32) + 0));
                    uint8_t t77 = (uint8_t)(t76 == ((uint8_t)0ULL));
                    if (!t77) {
                        goto gm_lb7;
                    }
                    uint32_t t78 = GM_LD(uint32_t, ((((uint8_t *)t75) + 32) + 8));
                    gm_l14 = t78;
                    void * t79 = GM_LD(void *, (((((uint8_t *)t75) + 32) + 8) + 8));
                    gm_l15 = t79;
                    uint32_t t80 = GM_LD(uint32_t, (((((uint8_t *)t75) + 32) + 8) + 16));
                    gm_l16 = t80;
                    {
                        void * t81 = gm_l0;
                        void * t82 = gm_l2;
                        void * t83 = gm_l0;
                        void * t84 = GM_LD(void *, ((uint8_t *)t83));
                        uint32_t t85 = gm_l14;
                        void * t86 = gm_f_handler_lit_bhej41i(t84, t85);
                        void * t87 = GM_LD(void *, (((uint8_t *)t86) + 24));
                        uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 24) + 8));
                        uint32_t t89 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 24));
                        uint64_t t90 = (uint64_t)t89;
                        uint64_t t91 = gm_f_us_cuv01fp(t90);
                        if ((uintptr_t)t91 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t91, t88, gm_src7nelggmsos42, 557, 61);
                        uint32_t t92 = GM_LD(uint32_t, (((uint8_t *)t87) + (uintptr_t)t91 * 4));
                        void * t93 = gm_l15;
                        uint32_t t94 = gm_l16;
                        gm_th2lqbo77pvsc t95;
                        memset(&t95, 0, sizeof t95);
                        gm_b16_8 t96 = gm_l3;
                        gm_tj2m9dbh1ekv6 t97 = gm_l4;
                        void * t98 = gm_l5;
                        void * t99 = gm_l6;
                        gm_b16_8 t100 = gm_l7;
                        gm_t5lf9i3n1r3co t101 = GM_LD(gm_t5lf9i3n1r3co, ((uint8_t *)&gm_l12));
                        gm_f_vm_invoke_lblrnek((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t81, t82, t92, t93, t94, &t101, ((uint8_t)1), &t95, t96, t97, t98, t99, t100);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                }
gm_lb7:;
                {
                    uint8_t t102 = GM_LD(uint8_t, ((((uint8_t *)t75) + 32) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)1ULL));
                    if (!t103) {
                        goto gm_lb8;
                    }
                    gm_b16_8 t104 = GM_LD(gm_b16_8, ((((uint8_t *)t75) + 32) + 8));
                    gm_l17 = t104;
                    gm_b16_8 t105 = GM_LD(gm_b16_8, (((((uint8_t *)t75) + 32) + 8) + 16));
                    gm_l18 = t105;
                    uint32_t t106 = GM_LD(uint32_t, (((((uint8_t *)t75) + 32) + 8) + 32));
                    gm_l19 = t106;
                    gm_b16_8 t107 = gm_l17;
                    gm_l20 = t107;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t108 = gm_l21;
                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t110 = (t108 < t109);
                            if (!t110) {
                                goto gm_lb9;
                            }
                            {
                                void * t111 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t113 = gm_l21;
                                {
                                    {
                                        uint32_t t114 = GM_LD(uint32_t, (((uint8_t *)t111) + (uintptr_t)t113 * 4));
                                        gm_l22 = t114;
                                        void * t115 = gm_l0;
                                        void * t116 = GM_LD(void *, ((uint8_t *)t115));
                                        uint32_t t117 = gm_l22;
                                        void * t118 = gm_f_handler_decl_ho6a0td(t116, t117);
                                        gm_l23 = t118;
                                        void * t119 = gm_l23;
                                        uint32_t t120 = GM_LD(uint32_t, ((uint8_t *)t119));
                                        void * t121 = gm_l11;
                                        uint32_t t122 = GM_LD(uint32_t, (((uint8_t *)t121) + 8));
                                        uint8_t t123 = (!(t120 == t122));
                                        if (t123) {
                                            gm_l36 = ((uint8_t)1);
                                        } else {
                                            void * t124 = gm_l23;
                                            void * t125 = (void *)((uint8_t *)t124);
                                            void * t126 = gm_l11;
                                            void * t127 = (void *)(((uint8_t *)t126) + 8);
                                            int32_t t128 = gm_f_cmp_ref_8ntrqll(t125, t127);
                                            uint8_t t129 = (!(t128 == ((int32_t)0LL)));
                                            gm_l36 = t129;
                                        }
                                        uint8_t t130 = gm_l36;
                                        if (t130) {
                                            goto gm_lb11;
                                        }
                                        {
                                            void * t131 = gm_l0;
                                            void * t132 = gm_l2;
                                            void * t133 = gm_l23;
                                            void * t134 = GM_LD(void *, (((uint8_t *)t133) + 48));
                                            uint64_t t135 = GM_LD(uint64_t, ((((uint8_t *)t133) + 48) + 8));
                                            uint32_t t136 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 24));
                                            uint64_t t137 = (uint64_t)t136;
                                            uint64_t t138 = gm_f_us_cuv01fp(t137);
                                            if ((uintptr_t)t138 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t138, t135, gm_src7nelggmsos42, 561, 44);
                                            uint32_t t139 = GM_LD(uint32_t, (((uint8_t *)t134) + (uintptr_t)t138 * 4));
                                            uint32_t t140 = gm_l19;
                                            gm_b16_8 t141 = gm_l18;
                                            gm_th2lqbo77pvsc t142;
                                            GM_ST(uint8_t, (uint8_t *)&t142 + 17, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t142 + 18, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t142 + 20, 0);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t142), t141);
                                            ((uint8_t *)&t142)[16] = 1;
                                            gm_b16_8 t143 = gm_l3;
                                            gm_tj2m9dbh1ekv6 t144 = gm_l4;
                                            void * t145 = gm_l5;
                                            void * t146 = gm_l6;
                                            gm_b16_8 t147 = gm_l7;
                                            gm_t5lf9i3n1r3co t148 = GM_LD(gm_t5lf9i3n1r3co, ((uint8_t *)&gm_l12));
                                            gm_f_vm_invoke_lblrnek((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t131, t132, t139, ((void *)0), t140, &t148, ((uint8_t)0), &t142, t143, t144, t145, t146, t147);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_fdone;
                                        }
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 558, 43);
                                }
gm_lb12:;
                            }
gm_lb11:;
                            uint64_t t149 = gm_l21;
                            uint64_t t150 = (uint64_t)((uint64_t)t149 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t150;
                        }
                    }
gm_lb9:;
                    goto gm_lb6;
                }
gm_lb8:;
                {
                    uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t75) + 32) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)2ULL));
                    if (!t152) {
                        goto gm_lb14;
                    }
                    goto gm_lb6;
                }
gm_lb14:;
                gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 556, 9);
            }
gm_lb6:;
        }
    }
    {
        void * t153 = gm_l0;
        gm_t2lqu8jsj511d t154 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t153));
        gm_l24 = t154;
        void * t155 = gm_l0;
        uint64_t t156 = GM_LD(uint64_t, ((((uint8_t *)t155) + 440) + 8));
        gm_l25 = t156;
        gm_l26 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t157 = gm_l26;
                uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t159 = (t157 < t158);
                if (!t159) {
                    goto gm_lb15;
                }
                {
                    void * t160 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t161 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t162 = gm_l26;
                    {
                        {
                            uint8_t t163 = GM_LD(uint8_t, ((((uint8_t *)t160) + (uintptr_t)t162 * 12) + 0));
                            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)0ULL));
                            if (!t164) {
                                goto gm_lb19;
                            }
                            uint32_t t165 = GM_LD(uint32_t, ((((uint8_t *)t160) + (uintptr_t)t162 * 12) + 4));
                            gm_l27 = t165;
                            void * t166 = gm_l0;
                            void * t167 = GM_LD(void *, (((uint8_t *)&F.l9) + 32));
                            uint64_t t168 = GM_LD(uint64_t, ((((uint8_t *)&F.l9) + 32) + 8));
                            uint64_t t169 = gm_l26;
                            if ((uintptr_t)t169 >= (uintptr_t)(t168)) gm_trap_index((uintptr_t)t169, t168, gm_src7nelggmsos42, 572, 28);
                            void * t170 = GM_LD(void *, (((uint8_t *)t167) + (uintptr_t)t169 * 8));
                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)t170) + 64));
                            gm_b16_8 t172 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t166, t171);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l28 = t172;
                            void * t173 = gm_l0;
                            gm_b16_8 t174 = gm_l28;
                            void * t175 = gm_l6;
                            uint32_t t176 = gm_l27;
                            uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)t175) + (uintptr_t)t176 * 8));
                            gm_f_wr_word_npte9fs(t173, t174, t177);
                            void * t178 = gm_l0;
                            void * t179 = (void *)(((uint8_t *)t178) + 440);
                            gm_b16_8 t180 = gm_l28;
                            gm_b0_1 t181 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t179, t180);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb18;
                        }
gm_lb19:;
                        {
                            uint8_t t182 = GM_LD(uint8_t, ((((uint8_t *)t160) + (uintptr_t)t162 * 12) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)1ULL));
                            if (!t183) {
                                goto gm_lb20;
                            }
                            uint32_t t184 = GM_LD(uint32_t, ((((uint8_t *)t160) + (uintptr_t)t162 * 12) + 4));
                            gm_l29 = t184;
                            uint32_t t185 = GM_LD(uint32_t, (((((uint8_t *)t160) + (uintptr_t)t162 * 12) + 4) + 4));
                            gm_l30 = t185;
                            void * t186 = gm_l0;
                            void * t187 = (void *)(((uint8_t *)t186) + 440);
                            void * t188 = gm_l6;
                            uint32_t t189 = gm_l29;
                            uint64_t t190 = (uint64_t)t189;
                            void * t191 = gm_f_fat_pnqciib(t188, t190);
                            uint32_t t192 = gm_l30;
                            uint64_t t193 = ((uintptr_t)t192) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t194;
                            GM_ST(void *, (uint8_t *)&t194, (void *)(((uint8_t *)t191 + (uintptr_t)((uint64_t)0ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t194 + 8, (uintptr_t)(t193));
                            gm_b0_1 t195 = gm_f_push_rluch9r((void *)NULL, cx, NULL, t187, t194);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb18;
                        }
gm_lb20:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 570, 9);
                    }
gm_lb18:;
                    uint64_t t196 = gm_l26;
                    uint64_t r197; bool o198 = __builtin_add_overflow(t196, ((uint64_t)1ULL), &r197);
                    if (o198) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 578, 9);
                    uint64_t t199 = r197;
                    gm_l26 = t199;
                }
gm_lb17:;
            }
        }
gm_lb15:;
    }
    {
        gm_t2doi72kmmlil t200;
        GM_ST(uint8_t, ((uint8_t *)&t200 + 0), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t200 + 1), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t200 + 2), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t200 + 3), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t200 + 4), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t200 + 5), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t200 + 6), ((uint8_t)0ULL));
        GM_ST(uint8_t, ((uint8_t *)&t200 + 7), ((uint8_t)0ULL));
        gm_l31 = t200;
        {
            {
                uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t202 = (uint8_t)(t201 == ((uint8_t)1ULL));
                if (!t202) {
                    goto gm_lb22;
                }
                void * t203 = (void *)((uint8_t *)&gm_l31);
                void * t204 = gm_l5;
                uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)t204) + 64));
                uint64_t t206 = gm_f_us_cuv01fp(t205);
                uint64_t t207 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t208 = (uintptr_t)t206;
                if (t207 > t208 || t208 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t207, t208, ((uint64_t)8ULL), gm_src7nelggmsos42, 582, 20);
                uint64_t t209 = ((uintptr_t)t206) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t210;
                GM_ST(void *, (uint8_t *)&t210, (void *)(((uint8_t *)t203 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t210 + 8, (uintptr_t)(t209));
                gm_l33 = t210;
                goto gm_lb21;
            }
gm_lb22:;
            {
                uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t212 = (uint8_t)(t211 == ((uint8_t)0ULL));
                if (!t212) {
                    goto gm_lb23;
                }
                void * t213 = gm_l5;
                uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)t213) + 64));
                uint8_t t215 = (t214 <= ((uint64_t)8ULL));
                if (t215) {
                    void * t216 = (void *)((uint8_t *)&gm_l31);
                    void * t217 = gm_l5;
                    uint64_t t218 = GM_LD(uint64_t, (((uint8_t *)t217) + 64));
                    uint64_t t219 = gm_f_us_cuv01fp(t218);
                    uint64_t t220 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t221 = (uintptr_t)t219;
                    if (t220 > t221 || t221 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t220, t221, ((uint64_t)8ULL), gm_src7nelggmsos42, 583, 35);
                    uint64_t t222 = ((uintptr_t)t219) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t223;
                    GM_ST(void *, (uint8_t *)&t223, (void *)(((uint8_t *)t216 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t223 + 8, (uintptr_t)(t222));
                    gm_l37 = t223;
                } else {
                    void * t224 = gm_l0;
                    void * t225 = gm_l5;
                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)t225) + 64));
                    gm_b16_8 t227 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t224, t226);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l37 = t227;
                }
                gm_b16_8 t228 = gm_l37;
                gm_l33 = t228;
                goto gm_lb21;
            }
gm_lb23:;
            {
                uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t230 = (uint8_t)(t229 == ((uint8_t)2ULL));
                if (!t230) {
                    goto gm_lb24;
                }
                uint32_t t231 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                gm_l32 = t231;
                void * t232 = gm_l6;
                uint32_t t233 = gm_l32;
                uint64_t t234 = (uint64_t)t233;
                void * t235 = gm_f_fat_pnqciib(t232, t234);
                void * t236 = gm_l5;
                uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)t236) + 64));
                uint64_t t238 = gm_f_us_cuv01fp(t237);
                uint64_t t239 = ((uintptr_t)t238) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t240;
                GM_ST(void *, (uint8_t *)&t240, (void *)(((uint8_t *)t235 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t240 + 8, (uintptr_t)(t239));
                gm_l33 = t240;
                goto gm_lb21;
            }
gm_lb24:;
            {
                uint8_t t241 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t242 = (uint8_t)(t241 == ((uint8_t)3ULL));
                if (!t242) {
                    goto gm_lb25;
                }
                gm_b16_8 t243 = gm_l7;
                gm_l33 = t243;
                goto gm_lb21;
            }
gm_lb25:;
            gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 581, 10);
        }
gm_lb21:;
        void * t244 = gm_l0;
        uint32_t t245 = gm_l1;
        void * t246 = gm_l5;
        gm_tl874t2atnlh3 t247 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t246) + 72));
        void * t248 = (void *)((uint8_t *)&F.l9);
        uint32_t t249 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 24));
        void * t250 = gm_l0;
        void * t251 = GM_LD(void *, (((uint8_t *)t250) + 440));
        uint64_t t252 = GM_LD(uint64_t, ((((uint8_t *)t250) + 440) + 8));
        uint64_t t253 = gm_l25;
        void * t254 = gm_l0;
        uint64_t t255 = GM_LD(uint64_t, ((((uint8_t *)t254) + 440) + 8));
        uint64_t t256 = (uintptr_t)t253;
        uint64_t t257 = (uintptr_t)t255;
        if (t256 > t257 || t257 > (uintptr_t)t252) gm_trap_slice(t256, t257, t252, gm_src7nelggmsos42, 587, 52);
        uint64_t t258 = ((uintptr_t)t255) - (uintptr_t)t253;
        gm_b16_8 t259;
        GM_ST(void *, (uint8_t *)&t259, (void *)(((uint8_t *)t251 + (uintptr_t)t253 * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t259 + 8, (uintptr_t)(t258));
        gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
        gm_b16_8 t261 = gm_l33;
        gm_f_perform_4kn6797((void *)&gm_l34, (void *)NULL, cx, NULL, t244, t245, t247, t248, t249, t260, t261);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t262 = gm_l0;
        void * t263 = (void *)(((uint8_t *)t262) + 440);
        uint64_t t264 = gm_l25;
        gm_f_truncate_j7f0pmi(t263, t264);
        void * t265 = gm_l0;
        gm_t2lqu8jsj511d t266 = gm_l24;
        gm_f_release_jn5kqdi(t265, GM_CONV(gm_csc7lc6jlkqkuq, t266));
        uint8_t t267 = (uint8_t)!((((uint8_t *)&gm_l34))[0] != 0);
        if (t267) {
        } else {
            gm_t76123gfet73g t268 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l34) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t268);
            goto gm_fdone;
        }
        {
            {
                uint8_t t269 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t270 = (uint8_t)(t269 == ((uint8_t)1ULL));
                if (!t270) {
                    goto gm_lb27;
                }
                uint32_t t271 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                gm_l35 = t271;
                void * t272 = gm_l6;
                uint32_t t273 = gm_l35;
                void * t274 = gm_l0;
                gm_b16_8 t275 = gm_l33;
                gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                uint64_t t277 = gm_f_rd_word_8flcq6o(t274, t276);
                GM_ST(uint64_t, (((uint8_t *)t272) + (uintptr_t)t273 * 8), t277);
                goto gm_lb26;
            }
gm_lb27:;
        }
gm_lb26:;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
extern __attribute__((aligned(4))) void gm_f_vm_put_args_80mc3gd(void * a0, void * a1, uint64_t a2, gm_b16_8 a3, void * a4, gm_b16_8 a5);
inline __attribute__((aligned(4))) void gm_f_vm_return_qeo1dqj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, uint32_t a2, gm_b16_8 a3) {
    struct gm_fr_vm_return_qeo1dqj F;
    void * gm_l0; /* m */
    gm_tbl8il92l97ut gm_l1; /* a */
    uint32_t gm_l2; /* base */
    gm_b16_8 gm_l3; /* dst */
    void * gm_l4; /* fr */
    uint64_t gm_l5; /* o */
    uint8_t gm_l6; /* is_err */
    gm_tcfa6l7reoosn gm_l7; /* r */
    GM_STACK_CHECK(&F, 252u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t4 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l4 = t4;
    void * t5 = gm_l4;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 136) + 8));
    uint8_t t7 = (t6 > ((uint64_t)0ULL));
    if (t7) {
        {
            {
                void * t8 = gm_l4;
                void * t9 = GM_LD(void *, (((uint8_t *)t8) + 16));
                uint8_t t10 = (uint8_t)(((((uint8_t *)t9) + 24))[8] != 0);
                if (!t10) {
                    goto gm_lb2;
                }
                uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
                gm_l5 = t11;
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t14 = gm_l5;
                uint64_t t15 = gm_f_us_cuv01fp(t14);
                if ((uintptr_t)t15 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t15, t13, gm_src7nelggmsos42, 408, 47);
                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t12) + (uintptr_t)t15 * 1));
                uint8_t t17 = (!(t16 == ((uint8_t)0ULL)));
                gm_l6 = t17;
                goto gm_lb1;
            }
gm_lb2:;
            gm_l6 = ((uint8_t)0);
        }
gm_lb1:;
        {
            void * t18 = gm_l0;
            gm_tbl8il92l97ut t19 = gm_l1;
            uint8_t t20 = gm_l6;
            gm_f_vm_unwind_vjclrtt((void *)&gm_l7, (void *)NULL, cx, NULL, t18, t19, ((uint64_t)0ULL), t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
        uint32_t t22 = gm_l2;
        uint8_t t23 = (!(t21 == t22));
        if (t23) {
            void * t24 = gm_l0;
            uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
            uint32_t t26 = gm_l2;
            gm_b0_1 t27 = gm_f_pop_ctx_jivp36j((void *)NULL, cx, NULL, t24, t25, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memmove(gm_out, ((uint8_t *)&gm_l7), 32);
            goto gm_fdone;
        }
    }
    uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
    uint32_t t29 = gm_l2;
    uint8_t t30 = (!(t28 == t29));
    if (t30) {
        void * t31 = gm_l0;
        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 8));
        uint32_t t33 = gm_l2;
        gm_b0_1 t34 = gm_f_pop_ctx_jivp36j((void *)NULL, cx, NULL, t31, t32, t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_vm_set_local_at_5s1ie5c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint64_t a3, uint32_t a4, uint32_t a5, uint64_t a6, void * a7) {
    struct gm_fr_vm_set_local_at_5s1ie5c F;
    void * gm_l0; /* m */
    void * gm_l1; /* fr */
    uint32_t gm_l2; /* l */
    uint64_t gm_l3; /* rel */
    uint32_t gm_l4; /* size */
    uint32_t gm_l5; /* align */
    uint64_t gm_l6; /* v */
    void * gm_l7; /* n */
    uint64_t gm_l8; /* addr */
    gm_b16_8 gm_l10; /* b */
    GM_STACK_CHECK(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_t833u93mr4iob gm_l11;
    gm_t934k1j7u70ct gm_l12;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l7;
        gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 72));
        void * t5 = gm_l1;
        uint32_t t6 = gm_l2;
        gm_f_local_addr_o51qq3k((void *)&gm_l11, (void *)NULL, cx, NULL, t2, t4, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t7) {
    } else {
        gm_t76123gfet73g t8 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l11) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
    gm_l8 = t9;
    {
        void * t10 = gm_l0;
        void * t11 = (void *)(((uint8_t *)t10) + 112);
        uint64_t t12 = gm_l8;
        uint64_t t13 = gm_l3;
        uint64_t r14; bool o15 = __builtin_add_overflow(t12, t13, &r14);
        if (o15) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 705, 27);
        uint64_t t16 = r14;
        uint32_t t17 = gm_l4;
        uint64_t t18 = (uint64_t)t17;
        uint32_t t19 = gm_l5;
        uint64_t t20 = (uint64_t)t19;
        gm_f_write_view_pebit6h((void *)&gm_l12, t11, t16, t18, t20);
    }
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t21) {
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
        gm_l10 = t22;
    } else {
        {
            memmove(((uint8_t *)&F.l9), (((uint8_t *)&gm_l12) + 8), 40);
        }
        {
            void * t23 = gm_l0;
            void * t24 = gm_l7;
            gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t24) + 72));
            gm_t76123gfet73g t26;
            gm_f_mem_trap_ecogko0((void *)&t26, (void *)NULL, cx, NULL, t23, t25, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l9)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t26);
            goto gm_fdone;
        }
    }
    void * t27 = gm_l0;
    gm_b16_8 t28 = gm_l10;
    uint64_t t29 = gm_l6;
    gm_f_wr_word_npte9fs(t27, t28, t29);
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_vm_set_upvar_at_1tld6eo(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, uint64_t a7, void * a8) {
    struct gm_fr_vm_set_upvar_at_1tld6eo F;
    void * gm_l0; /* m */
    void * gm_l1; /* env */
    uint32_t gm_l2; /* levels */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* rel */
    uint32_t gm_l5; /* size */
    uint32_t gm_l6; /* align */
    uint64_t gm_l7; /* v */
    void * gm_l8; /* n */
    void * gm_l9; /* e */
    void * gm_l10; /* up */
    uint64_t gm_l11; /* i */
    uint64_t gm_l12; /* o */
    GM_STACK_CHECK(&F, 613u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    gm_l8 = a8;
    void * gm_l13;
    uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
        gm_l9 = t5;
    } else {
        void * t6 = gm_l0;
        void * t7 = gm_l8;
        gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sco971hnpq7nk));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(48));
        gm_t76123gfet73g t10;
        gm_f_trap_qh84l9d((void *)&t10, (void *)NULL, cx, NULL, t6, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    void * t11 = gm_l9;
    uint32_t t12 = gm_l2;
    uint32_t x15 = t12;
    uint32_t r13 = (uint32_t)(x15 - ((uint32_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_src7nelggmsos42, 687, 23);
    uint32_t t16 = r13;
    void * t17 = gm_f_frame_up_ghkkuqg(t11, t16);
    gm_l13 = t17;
    uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
    if (t18) {
        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l13));
        gm_l10 = t19;
    } else {
        void * t20 = gm_l0;
        void * t21 = gm_l8;
        gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 72));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sco971hnpq7nk));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(48));
        gm_t76123gfet73g t24;
        gm_f_trap_qh84l9d((void *)&t24, (void *)NULL, cx, NULL, t20, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    uint32_t t25 = gm_l3;
    uint64_t t26 = (uint64_t)t25;
    gm_l11 = t26;
    {
        {
            void * t27 = gm_l10;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 64));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 64) + 8));
            uint64_t t30 = gm_l11;
            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src7nelggmsos42, 689, 8);
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t28) + (uintptr_t)t30 * 8));
            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
            if (!t32) {
                goto gm_lb2;
            }
            void * t33 = gm_l10;
            void * t34 = GM_LD(void *, (((uint8_t *)t33) + 16));
            void * t35 = GM_LD(void *, (((uint8_t *)t34) + 112));
            uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 112) + 8));
            uint64_t t37 = gm_l11;
            if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_src7nelggmsos42, 689, 31);
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)t37 * 1));
            uint8_t t39 = (uint8_t)!t38;
            if (!t39) {
                goto gm_lb2;
            }
            void * t40 = gm_l10;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 16));
            void * t42 = GM_LD(void *, (((uint8_t *)t41) + 64));
            uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 64) + 8));
            uint64_t t44 = gm_l11;
            if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_src7nelggmsos42, 690, 17);
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t42) + (uintptr_t)t44 * 8));
            uint64_t t46 = gm_f_us_cuv01fp(t45);
            uint32_t t47 = gm_l4;
            uint64_t t48 = (uint64_t)t47;
            uint64_t r49; bool o50 = __builtin_add_overflow(t46, t48, &r49);
            if (o50) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 690, 14);
            uint64_t t51 = r49;
            gm_l12 = t51;
            void * t52 = gm_l0;
            void * t53 = gm_l10;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 48));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 48) + 8));
            uint64_t t56 = gm_l12;
            uint64_t t57 = gm_l12;
            uint32_t t58 = gm_l5;
            uint64_t t59 = (uint64_t)t58;
            uint64_t r60; bool o61 = __builtin_add_overflow(t57, t59, &r60);
            if (o61) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 691, 31);
            uint64_t t62 = r60;
            uint64_t t63 = (uintptr_t)t56;
            uint64_t t64 = (uintptr_t)t62;
            if (t63 > t64 || t64 > (uintptr_t)t55) gm_trap_slice(t63, t64, t55, gm_src7nelggmsos42, 691, 19);
            uint64_t t65 = ((uintptr_t)t62) - (uintptr_t)t56;
            gm_b16_8 t66;
            GM_ST(void *, (uint8_t *)&t66, (void *)(((uint8_t *)t54 + (uintptr_t)t56 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(t65));
            uint64_t t67 = gm_l7;
            gm_f_wr_word_npte9fs(t52, t66, t67);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t68 = gm_l0;
    void * t69 = gm_l10;
    uint32_t t70 = gm_l3;
    uint32_t t71 = gm_l4;
    uint64_t t72 = (uint64_t)t71;
    uint32_t t73 = gm_l5;
    uint32_t t74 = gm_l6;
    uint64_t t75 = gm_l7;
    void * t76 = gm_l8;
    gm_f_vm_set_local_at_5s1ie5c((void *)&(*(gm_tcfa6l7reoosn *)gm_out), (void *)NULL, cx, NULL, t68, t69, t70, t72, t73, t74, t75, t76);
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
inline __attribute__((aligned(4))) void gm_f_vm_unwind_vjclrtt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tbl8il92l97ut a1, uint64_t a2, uint8_t a3) {
    struct gm_fr_vm_unwind_vjclrtt F;
    void * gm_l0; /* m */
    gm_tbl8il92l97ut gm_l1; /* a */
    uint64_t gm_l2; /* height */
    uint8_t gm_l3; /* run_err */
    void * gm_l4; /* fr */
    gm_tlhuadprutvd6 gm_l5; /* d */
    gm_t2lqu8jsj511d gm_l6; /* mk */
    gm_tcfa6l7reoosn gm_l7; /* r */
    gm_t76123gfet73g gm_l8; /* f */
    GM_STACK_CHECK(&F, 419u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tjq95nkjmop62 gm_l9;
    uint8_t gm_l10;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
    gm_l4 = t10;
    {
        for (;;) {
            void * t11 = gm_l4;
            uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 136) + 8));
            uint64_t t13 = gm_l2;
            uint8_t t14 = (t12 > t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                {
                    void * t15 = gm_l4;
                    void * t16 = (void *)(((uint8_t *)t15) + 136);
                    gm_f_pop_bmhfk7r((void *)&gm_l9, t16);
                }
                uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l9))[32] != 0);
                if (t17) {
                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l9), 32);
                } else {
                    goto gm_lb1;
                }
                {
                    {
                        uint8_t t18 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
                        if (!t18) {
                            goto gm_lb5;
                        }
                        uint8_t t19 = gm_l3;
                        uint8_t t20 = (uint8_t)!t19;
                        if (!t20) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                }
gm_lb4:;
                void * t21 = gm_l0;
                gm_t2lqu8jsj511d t22 = GM_CONV(gm_t2lqu8jsj511d, gm_f_mark_kpppm1j(t21));
                gm_l6 = t22;
                {
                    void * t23 = gm_l0;
                    void * t24 = gm_l4;
                    uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 16));
                    gm_tbl8il92l97ut t26;
                    GM_ST(uint32_t, (uint8_t *)&t26 + 12, 0);
                    GM_ST(void *, ((uint8_t *)&t26 + 0), t24);
                    GM_ST(uint32_t, ((uint8_t *)&t26 + 8), t25);
                    void * t27 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                    gm_f_vm_sub_uskpr78((void *)&gm_l7, (void *)NULL, cx, NULL, t23, t26, t27);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t28 = gm_l0;
                gm_t2lqu8jsj511d t29 = gm_l6;
                gm_f_release_jn5kqdi(t28, GM_CONV(gm_csc7lc6jlkqkuq, t29));
                uint8_t t30 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t30) {
                } else {
                    {
                        memmove(((uint8_t *)&gm_l8), (((uint8_t *)&gm_l7) + 8), 24);
                    }
                    {
                        {
                            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)4ULL));
                            if (!t32) {
                                goto gm_lb7;
                            }
                            gm_l10 = ((uint8_t)1);
                            goto gm_lb6;
                        }
gm_lb7:;
                        {
                            gm_l10 = ((uint8_t)0);
                            goto gm_lb6;
                        }
gm_lb8:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 427, 16);
                    }
gm_lb6:;
                    uint8_t t33 = gm_l10;
                    if (t33) {
                        gm_t76123gfet73g t34 = GM_LD(gm_t76123gfet73g, ((uint8_t *)&gm_l8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t34);
                        goto gm_fdone;
                    }
                    {
                        void * t35 = gm_l0;
                        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 20));
                        gm_b16_8 t37;
                        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_ssdq5556n77en));
                        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(41));
                        gm_t76123gfet73g t38;
                        gm_f_trap_qh84l9d((void *)&t38, (void *)NULL, cx, NULL, t35, t36, t37);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t38);
                        goto gm_fdone;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_vm_upvar_at_ss4bvoh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, uint32_t a4, uint32_t a5, uint32_t a6, void * a7) {
    struct gm_fr_vm_upvar_at_ss4bvoh F;
    void * gm_l0; /* m */
    void * gm_l1; /* env */
    uint32_t gm_l2; /* levels */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* rel */
    uint32_t gm_l5; /* size */
    uint32_t gm_l6; /* align */
    void * gm_l7; /* n */
    void * gm_l8; /* e */
    void * gm_l9; /* up */
    uint64_t gm_l10; /* i */
    uint64_t gm_l11; /* o */
    GM_STACK_CHECK(&F, 613u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    void * gm_l12;
    uint8_t t4 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l1)) != 0);
    if (t4) {
        void * t5 = GM_LD(void *, ((uint8_t *)&gm_l1));
        gm_l8 = t5;
    } else {
        void * t6 = gm_l0;
        void * t7 = gm_l7;
        gm_tl874t2atnlh3 t8 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t7) + 72));
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sco971hnpq7nk));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(48));
        gm_t76123gfet73g t10;
        gm_f_trap_qh84l9d((void *)&t10, (void *)NULL, cx, NULL, t6, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t10);
        goto gm_fdone;
    }
    void * t11 = gm_l8;
    uint32_t t12 = gm_l2;
    uint32_t x15 = t12;
    uint32_t r13 = (uint32_t)(x15 - ((uint32_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_src7nelggmsos42, 676, 23);
    uint32_t t16 = r13;
    void * t17 = gm_f_frame_up_ghkkuqg(t11, t16);
    gm_l12 = t17;
    uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l12)) != 0);
    if (t18) {
        void * t19 = GM_LD(void *, ((uint8_t *)&gm_l12));
        gm_l9 = t19;
    } else {
        void * t20 = gm_l0;
        void * t21 = gm_l7;
        gm_tl874t2atnlh3 t22 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t21) + 72));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sco971hnpq7nk));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(48));
        gm_t76123gfet73g t24;
        gm_f_trap_qh84l9d((void *)&t24, (void *)NULL, cx, NULL, t20, t22, t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 1;
        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    uint32_t t25 = gm_l3;
    uint64_t t26 = (uint64_t)t25;
    gm_l10 = t26;
    {
        {
            void * t27 = gm_l9;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 64));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 64) + 8));
            uint64_t t30 = gm_l10;
            if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_src7nelggmsos42, 678, 8);
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t28) + (uintptr_t)t30 * 8));
            uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
            if (!t32) {
                goto gm_lb2;
            }
            void * t33 = gm_l9;
            void * t34 = GM_LD(void *, (((uint8_t *)t33) + 16));
            void * t35 = GM_LD(void *, (((uint8_t *)t34) + 112));
            uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 112) + 8));
            uint64_t t37 = gm_l10;
            if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_src7nelggmsos42, 678, 31);
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)t37 * 1));
            uint8_t t39 = (uint8_t)!t38;
            if (!t39) {
                goto gm_lb2;
            }
            void * t40 = gm_l9;
            void * t41 = GM_LD(void *, (((uint8_t *)t40) + 16));
            void * t42 = GM_LD(void *, (((uint8_t *)t41) + 64));
            uint64_t t43 = GM_LD(uint64_t, ((((uint8_t *)t41) + 64) + 8));
            uint64_t t44 = gm_l10;
            if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_src7nelggmsos42, 679, 17);
            uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)t42) + (uintptr_t)t44 * 8));
            uint64_t t46 = gm_f_us_cuv01fp(t45);
            uint32_t t47 = gm_l4;
            uint64_t t48 = (uint64_t)t47;
            uint64_t r49; bool o50 = __builtin_add_overflow(t46, t48, &r49);
            if (o50) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 679, 14);
            uint64_t t51 = r49;
            gm_l11 = t51;
            void * t52 = gm_l0;
            void * t53 = gm_l9;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 48));
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 48) + 8));
            uint64_t t56 = gm_l11;
            uint64_t t57 = gm_l11;
            uint32_t t58 = gm_l5;
            uint64_t t59 = (uint64_t)t58;
            uint64_t r60; bool o61 = __builtin_add_overflow(t57, t59, &r60);
            if (o61) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 680, 38);
            uint64_t t62 = r60;
            uint64_t t63 = (uintptr_t)t56;
            uint64_t t64 = (uintptr_t)t62;
            if (t63 > t64 || t64 > (uintptr_t)t55) gm_trap_slice(t63, t64, t55, gm_src7nelggmsos42, 680, 26);
            uint64_t t65 = ((uintptr_t)t62) - (uintptr_t)t56;
            gm_b16_8 t66;
            GM_ST(void *, (uint8_t *)&t66, (void *)(((uint8_t *)t54 + (uintptr_t)t56 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(t65));
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
            uint64_t t68 = gm_f_rd_word_8flcq6o(t52, t67);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 24, 0);
            ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out))[0] = 0;
            GM_ST(uint64_t, ((uint8_t *)&(*(gm_t833u93mr4iob *)gm_out) + 8), t68);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t69 = gm_l0;
    void * t70 = gm_l9;
    uint32_t t71 = gm_l3;
    uint32_t t72 = gm_l4;
    uint64_t t73 = (uint64_t)t72;
    uint32_t t74 = gm_l5;
    uint32_t t75 = gm_l6;
    void * t76 = gm_l7;
    gm_f_vm_local_at_onhr3gn((void *)&(*(gm_t833u93mr4iob *)gm_out), (void *)NULL, cx, NULL, t69, t70, t71, t73, t74, t75, t76);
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
inline __attribute__((aligned(4))) uint32_t gm_f_vm_with_decl_6uvg7c8(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, gm_b16_8 a3, uint32_t a4, uint32_t a5, uint32_t a6) {
    struct gm_fr_vm_with_decl_6uvg7c8 F;
    void * gm_l0; /* m */
    void * gm_l1; /* fr */
    uint32_t gm_l2; /* cx */
    gm_b16_8 gm_l3; /* decls */
    uint32_t gm_l4; /* at */
    uint32_t gm_l5; /* size */
    uint32_t gm_l6; /* label */
    uint64_t gm_l7; /* o */
    gm_b16_8 gm_l8; /* value */
    uint32_t gm_l9; /* c */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l12; /* d */
    GM_STACK_CHECK(&F, 505u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    uint32_t t7 = gm_l4;
    uint64_t t8 = (uint64_t)t7;
    gm_l7 = t8;
    void * t9 = gm_l1;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 48));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 48) + 8));
    uint64_t t12 = gm_l7;
    uint64_t t13 = gm_l7;
    uint32_t t14 = gm_l5;
    uint64_t t15 = (uint64_t)t14;
    uint64_t r16; bool o17 = __builtin_add_overflow(t13, t15, &r16);
    if (o17) gm_trap("integer overflow in `+`", gm_src7nelggmsos42, 385, 26);
    uint64_t t18 = r16;
    uint64_t t19 = (uintptr_t)t12;
    uint64_t t20 = (uintptr_t)t18;
    if (t19 > t20 || t20 > (uintptr_t)t11) gm_trap_slice(t19, t20, t11, gm_src7nelggmsos42, 385, 14);
    uint64_t t21 = ((uintptr_t)t18) - (uintptr_t)t12;
    gm_b16_8 t22;
    GM_ST(void *, (uint8_t *)&t22, (void *)(((uint8_t *)t10 + (uintptr_t)t12 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(t21));
    gm_l8 = t22;
    uint32_t t23 = gm_l2;
    gm_l9 = t23;
    gm_b16_8 t24 = gm_l3;
    gm_l10 = t24;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t25 = gm_l11;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t27 = (t25 < t26);
            if (!t27) {
                goto gm_lb1;
            }
            {
                void * t28 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t30 = gm_l11;
                {
                    {
                        uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)t28) + (uintptr_t)t30 * 4));
                        gm_l12 = t31;
                        {
                            void * t32 = gm_l0;
                            uint32_t t33 = gm_l9;
                            void * t34 = gm_l0;
                            void * t35 = GM_LD(void *, ((uint8_t *)t34));
                            uint32_t t36 = gm_l12;
                            void * t37 = gm_f_handler_decl_ho6a0td(t35, t36);
                            gm_b16_8 t38 = gm_l3;
                            gm_b16_8 t39 = gm_l8;
                            uint32_t t40 = gm_l2;
                            gm_td7tfovebirdn t41;
                            GM_ST(uint32_t, (uint8_t *)&t41 + 36, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t38);
                            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t39);
                            GM_ST(uint32_t, ((uint8_t *)&t41 + 32), t40);
                            void * t42 = gm_l1;
                            uint64_t t43 = GM_LD(uint64_t, ((uint8_t *)t42));
                            uint32_t t44 = gm_l6;
                            void * t45 = gm_l1;
                            gm_tte9vgf6noic9 t46;
                            GM_ST(uint8_t, (uint8_t *)&t46 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t46 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t46 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_td7tfovebirdn, ((uint8_t *)&t46 + 8), t41);
                            uint32_t t47 = gm_f_push_ctx_1rv0jgf((void *)NULL, cx, NULL, t32, t33, &(*(gm_tiilmfd16v3fc *)((uint8_t *)t37)), &t46, t43, t44, t45);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l9 = t47;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nelggmsos42, 387, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t48 = gm_l11;
            uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t49;
        }
    }
gm_lb1:;
    uint32_t t50 = gm_l9;
    F.ret = t50;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
