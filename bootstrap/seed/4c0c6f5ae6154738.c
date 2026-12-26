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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c644mb9o5bq_t;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_cskjv6t053tkje { uint32_t f0; uint64_t f1; } gm_cskjv6t053tkje;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; } gm_tb1msgo1fu1n3;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint64_t a[3]; } gm_tc0nbpdhofi37;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint32_t f7; } gm_tu4r32bi6mhcq;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_cskjv6t053tkje) == 16 && _Alignof(gm_cskjv6t053tkje) == 8 && offsetof(gm_cskjv6t053tkje, f0) == 0 && offsetof(gm_cskjv6t053tkje, f1) == 8, "layout of `Char`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_tl874t2atnlh3 f1; } gm_t2eb59dvglnle;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; uint32_t f2; uint8_t pe[4]; } gm_t3jim1gvsdr87;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tqs5p4n2tq19v f0; gm_tqs5p4n2tq19v f1; } gm_t5r6k0fdcfsb3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; gm_t9qkh0rsooc8d f6; } gm_t6ofeqo2h242p;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tb1msgo1fu1n3) == 5 && _Alignof(gm_tb1msgo1fu1n3) == 1 && offsetof(gm_tb1msgo1fu1n3, f0) == 0 && offsetof(gm_tb1msgo1fu1n3, f1) == 1 && offsetof(gm_tb1msgo1fu1n3, f2) == 2 && offsetof(gm_tb1msgo1fu1n3, f3) == 3 && offsetof(gm_tb1msgo1fu1n3, f4) == 4, "layout of `(u8, u8, u8, u8, u8)`");
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tc0nbpdhofi37) == 24 && _Alignof(gm_tc0nbpdhofi37) == 8 && offsetof(gm_tc0nbpdhofi37, a) == 0, "layout of `[3]usize`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; uint64_t f1; } gm_te0mgnjdphs16;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tu4r32bi6mhcq) == 32 && _Alignof(gm_tu4r32bi6mhcq) == 4 && offsetof(gm_tu4r32bi6mhcq, f0) == 0 && offsetof(gm_tu4r32bi6mhcq, f1) == 4 && offsetof(gm_tu4r32bi6mhcq, f2) == 8 && offsetof(gm_tu4r32bi6mhcq, f3) == 12 && offsetof(gm_tu4r32bi6mhcq, f4) == 16 && offsetof(gm_tu4r32bi6mhcq, f5) == 20 && offsetof(gm_tu4r32bi6mhcq, f6) == 24 && offsetof(gm_tu4r32bi6mhcq, f7) == 28, "layout of `(u32, u32, u32, u32, u32, u32, u32, u32)`");
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t2792tsg5eg72;
_Static_assert(sizeof(gm_t2eb59dvglnle) == 16 && _Alignof(gm_t2eb59dvglnle) == 4 && offsetof(gm_t2eb59dvglnle, f0) == 0 && offsetof(gm_t2eb59dvglnle, f1) == 4, "layout of `Bracket`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
_Static_assert(sizeof(gm_t3jim1gvsdr87) == 40 && _Alignof(gm_t3jim1gvsdr87) == 8 && offsetof(gm_t3jim1gvsdr87, f0) == 0 && offsetof(gm_t3jim1gvsdr87, f1) == 16 && offsetof(gm_t3jim1gvsdr87, f2) == 32, "layout of `DocComment`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t5r6k0fdcfsb3) == 4 && _Alignof(gm_t5r6k0fdcfsb3) == 1 && offsetof(gm_t5r6k0fdcfsb3, f0) == 0 && offsetof(gm_t5r6k0fdcfsb3, f1) == 2, "layout of `(?u8, ?u8)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t6ofeqo2h242p) == 7 && _Alignof(gm_t6ofeqo2h242p) == 1 && offsetof(gm_t6ofeqo2h242p, f0) == 0 && offsetof(gm_t6ofeqo2h242p, f1) == 1 && offsetof(gm_t6ofeqo2h242p, f2) == 2 && offsetof(gm_t6ofeqo2h242p, f3) == 3 && offsetof(gm_t6ofeqo2h242p, f4) == 4 && offsetof(gm_t6ofeqo2h242p, f5) == 5 && offsetof(gm_t6ofeqo2h242p, f6) == 6, "layout of `(Command, Command, Command, Command, Command, Command, Command)`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_te0mgnjdphs16) == 16 && _Alignof(gm_te0mgnjdphs16) == 8 && offsetof(gm_te0mgnjdphs16, f0) == 0 && offsetof(gm_te0mgnjdphs16, f1) == 8, "layout of `Chunk`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint64_t f2; void * f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_tc0nbpdhofi37 f7; gm_trqfvmjtt4sij f8; uint8_t f9; uint8_t pe[7]; } gm_tmedovnrnumn6;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; } gm_tr8dvlu9ik4gj;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t2eb59dvglnle f0; uint8_t f1; uint8_t pe[3]; } gm_tu1ap1uj3psaf;
_Static_assert(sizeof(gm_t2792tsg5eg72) == 64 && _Alignof(gm_t2792tsg5eg72) == 8 && offsetof(gm_t2792tsg5eg72, f0) == 0 && offsetof(gm_t2792tsg5eg72, f1) == 40 && offsetof(gm_t2792tsg5eg72, f2) == 48 && offsetof(gm_t2792tsg5eg72, f3) == 56, "layout of `Diagnostics`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
_Static_assert(sizeof(gm_tmedovnrnumn6) == 232 && _Alignof(gm_tmedovnrnumn6) == 8 && offsetof(gm_tmedovnrnumn6, f0) == 0 && offsetof(gm_tmedovnrnumn6, f1) == 8 && offsetof(gm_tmedovnrnumn6, f2) == 24 && offsetof(gm_tmedovnrnumn6, f3) == 32 && offsetof(gm_tmedovnrnumn6, f4) == 40 && offsetof(gm_tmedovnrnumn6, f5) == 80 && offsetof(gm_tmedovnrnumn6, f6) == 120 && offsetof(gm_tmedovnrnumn6, f7) == 160 && offsetof(gm_tmedovnrnumn6, f8) == 184 && offsetof(gm_tmedovnrnumn6, f9) == 224, "layout of `Lexer`");
_Static_assert(sizeof(gm_tr8dvlu9ik4gj) == 120 && _Alignof(gm_tr8dvlu9ik4gj) == 8 && offsetof(gm_tr8dvlu9ik4gj, f0) == 0 && offsetof(gm_tr8dvlu9ik4gj, f1) == 40 && offsetof(gm_tr8dvlu9ik4gj, f2) == 80, "layout of `Extras`");
_Static_assert(sizeof(gm_tu1ap1uj3psaf) == 20 && _Alignof(gm_tu1ap1uj3psaf) == 4 && offsetof(gm_tu1ap1uj3psaf, f0) == 0 && offsetof(gm_tu1ap1uj3psaf, f1) == 16, "layout of `?Bracket`");
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
struct gm_fr_add_label_50fj7vv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_backtick_run_l95fb09 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_block_comment_fvce7qt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_byte_b4v8vul {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_c_equality_u566nc4 {
    gm_frame h;
    gm_t4gut2c9fj1kt l10; /* d */
    gm_b0_1 ret;
};
struct gm_fr_close_all_brackets_bql4j88 {
    gm_frame h;
    gm_t4gut2c9fj1kt l6; /* d */
    gm_b0_1 ret;
};
struct gm_fr_close_bracket_tbjprpe {
    gm_frame h;
    gm_t4gut2c9fj1kt l11; /* d */
    gm_b0_1 ret;
};
struct gm_fr_closed_kind_830dbi1 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_closer_fus0off {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_closing_na3a1ur {
    gm_frame h;
    gm_taari1s0m51a7 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_current_char_ctktsl2 {
    gm_frame h;
    gm_tb31k5l794t7p ret;
};
struct gm_fr_declaration_starts_at_mp730g1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_diagnostics_n3kkhf4 {
    gm_frame h;
    gm_t2792tsg5eg72 ret;
};
struct gm_fr_emit_ekvv703 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_1th396a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3pd55t2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_hc7thq6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jbu9fo3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qbupbr6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_p5r0d56 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_flavors_qsu4oq0 {
    gm_frame h;
    gm_t6ofeqo2h242p ret;
};
struct gm_fr_format_7a5f58b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_d7osfot {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_daod35i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dsta2ql {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_fuvjr35 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g637ghi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i801868 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ooibcq2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_pscs6r9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t32jdqr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_t4ivgd1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_errors_if7ai0m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_inline_comment_end_8i5h1eq {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_is_alnum_n81ervr {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_alpha_12215ga {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_ascii_space_t2ltvst {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_digit_2hoggnj {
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
struct gm_fr_is_lower_4ebokoh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unicode_space_b2m9rku {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_upper_iekrftp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_lex_dc8mbmf {
    gm_frame h;
    gm_tmedovnrnumn6 l3; /* lx */
    gm_tr8dvlu9ik4gj ret;
};
struct gm_fr_lex_recovering_obo2892 {
    gm_frame h;
    gm_t2792tsg5eg72 l3; /* first */
    gm_tmedovnrnumn6 l4; /* lx */
    gm_tr8dvlu9ik4gj l5; /* out */
    gm_t4gut2c9fj1kt l8; /* d */
    gm_tmedovnrnumn6 l9; /* again */
    gm_tr8dvlu9ik4gj ret;
};
struct gm_fr_lex_token_h8g44s4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lex_word_9li16te {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_line_comment_s71u8hq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_2iogcnb {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5o6u5a9 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_lpokg1m {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_prbqo9j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lone_cr_ktb0jvm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_new_lexer_dm12g12 {
    gm_frame h;
    gm_tmedovnrnumn6 ret;
};
struct gm_fr_one_or_two_lava5tu {
    gm_frame h;
    gm_te0mgnjdphs16 ret;
};
struct gm_fr_open_bracket_3kcj4k8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_opener_8hqhoc3 {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_peek_72bostn {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_peek_at_74p8lkq {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_pop_1q0s3gu {
    gm_frame h;
    gm_tu1ap1uj3psaf ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_kiclmcn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_o6f0em6 {
    gm_frame h;
    gm_t3jim1gvsdr87 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_pnf14h1 {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_vs3f95a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_13c41om {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8skjmj4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_bnsp8p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ci9rduq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_i65s8oj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_run_v26is74 {
    gm_frame h;
    gm_tr8dvlu9ik4gj ret;
};
struct gm_fr_scan_ident_h1b2n4u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_scan_punct_ecrh51c {
    gm_frame h;
    gm_taari1s0m51a7 ret;
};
struct gm_fr_second_word_end_dpnj7g8 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_skip_trivia_014s7ai {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_span_64igq5o {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_tg7cev6 {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_truncate_h4ov51t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unexpected_char_r3t8d4c {
    gm_frame h;
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint64_t gm_f_backtick_run_l95fb09(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_byte_b4v8vul(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_closed_kind_830dbi1(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_closer_fus0off(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_closing_na3a1ur(const void * a0);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_closing_na3a1ur_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_cskjv6t053tkje gm_f_current_char_ctktsl2(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_declaration_starts_at_mp730g1(void * a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_declaration_starts_at_mp730g1_c(void * a0, uint64_t a1, gm_t3fcbuehh3bs2 a2);
__attribute__((aligned(4))) gm_cskjv6t053tkje gm_f_decode_jrk6b03(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3pd55t2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hc7thq6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qbupbr6(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t6ofeqo2h242p gm_f_flavors_qsu4oq0(uint8_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_dq6oc41_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_inline_comment_end_8i5h1eq(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alnum_n81ervr(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_alpha_12215ga(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ascii_space_t2ltvst(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_cont_317fpdb(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_ident_start_rjefpfm(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_lower_4ebokoh(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_unicode_space_b2m9rku(uint32_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_upper_iekrftp(uint8_t a0);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_keyword_from_1ofmh1u(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_line_string_tbbaaer(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_line_string_tbbaaer_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_line_string_tbbaaer_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_line_string_tbbaaer_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_lex_recovering_obo2892(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_lex_recovering_obo2892_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) gm_te0mgnjdphs16 gm_f_one_or_two_lava5tu(uint8_t a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_opener_8hqhoc3(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_72bostn(void * a0);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_at_74p8lkq(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_1q0s3gu(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_punct_text_ov4r40u(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_run_v26is74(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_run_v26is74_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_run_v26is74_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_run_v26is74_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_scan_ident_h1b2n4u(void * a0);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_scan_punct_ecrh51c(void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_second_word_end_dpnj7g8(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_64igq5o(uint32_t a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_tg7cev6(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_truncate_h4ov51t(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
extern const gm_c644mb9o5bq_t gm_c644mb9o5bq[1] __attribute__((aligned(8)));
extern const uint8_t gm_c6kn01arktm[3] __attribute__((aligned(1)));
extern const uint8_t gm_ctnmpp4ogi4[3] __attribute__((aligned(1)));
extern const uint8_t gm_s0irgfjsc3pat[76];
extern const uint8_t gm_s1c4sfff8ac39[7];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s5t1b3eks758h[27];
extern const uint8_t gm_s8cr606ter6p9[39];
extern const uint8_t gm_s9r64t1166q1f[5];
extern const uint8_t gm_sb2k9e71jsraf[7];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_scvhpklutvpjg[4];
extern const uint8_t gm_sd25v201ev3d4[30];
extern const uint8_t gm_sd2govamr7pc4[76];
extern const uint8_t gm_setftr5leknrn[23];
extern const uint8_t gm_sf50oc24o4dhk[11];
extern const uint8_t gm_sgpdmvc9s0d2p[3];
extern const uint8_t gm_sic5vsema0r36[8];
extern const uint8_t gm_sj8ptihcm0srb[51];
extern const uint8_t gm_smrmke0a8tkf0[120];
extern const uint8_t gm_sn1puqmdafub0[14];
extern const uint8_t gm_sp02l2e4viomq[26];
extern const uint8_t gm_sphr6fu31dtrl[3];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr4vl7ov3g7t6[55];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const char gm_srcvmmksi0829pa[];
extern const uint8_t gm_srfagufvviad7[6];
extern const uint8_t gm_srh29phg8b30r[4];
extern const uint8_t gm_ss67f0gmfen1m[3];
extern const uint8_t gm_stnlf4pvbut1c[3];
extern const uint8_t gm_svbhcvlahd4n2[3];
extern const gm_tmpl gm_tpl1bno78mc58dl;
extern const gm_tmpl gm_tpla4jdv6pnguh4;
extern const gm_tmpl gm_tplav4294nbj9c7;
extern const gm_tmpl gm_tplfqr816g9de0k;
extern const gm_tmpl gm_tplgan4klju39em;
extern const gm_tmpl gm_tplhphg08jcb4qr;
extern const gm_tmpl gm_tplk6g6bjh5rkat;
extern const gm_tmpl gm_tpllcp8fo2sqc1r;
extern const gm_tmpl gm_tplsrr2cfplv9ff;
extern const gm_tmpl gm_tplv8tsq846c0lj;
extern const gm_tmpl gm_tplvvic2bq8a97l;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b) {
    if (a[1] != b[1]) return false;
    return !a[1] || gm_eqjmccqdb90f(a, b);
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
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
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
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
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn_s3ehn79((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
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
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn_s8bq5vr((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_label_50fj7vv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_add_label_50fj7vv F;
    void * gm_l0; /* d */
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
    void * t3 = (void *)(((uint8_t *)t2) + 40);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_b16_8 t5 = gm_l2;
    gm_tbgd14esf0jvi t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 16), t5);
    gm_b0_1 t7 = gm_f_push_kiclmcn_sso7d0d((void *)NULL, cx, NULL, t3, &t6);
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_byte_b4v8vul(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_byte_b4v8vul F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint64_t t5 = gm_l1;
    uint8_t t6 = (t5 < t4);
    if (t6) {
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
        gm_tqs5p4n2tq19v t8;
        GM_ST(uint8_t, ((uint8_t *)&t8), t7);
        ((uint8_t *)&t8)[1] = 1;
        gm_l2 = t8;
    } else {
        gm_tqs5p4n2tq19v t9;
        memset(&t9, 0, sizeof t9);
        gm_l2 = t9;
    }
    gm_tqs5p4n2tq19v t10 = gm_l2;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_closed_kind_830dbi1(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_closed_kind_830dbi1 F;
    gm_t9qkh0rsooc8d gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l1;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)63ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t8;
            GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)0ULL));
            gm_l1 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)65ULL));
            if (!t10) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t11;
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)1ULL));
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
            gm_l1 = t12;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 46, 47);
    }
gm_lb1:;
    gm_t9qkh0rsooc8d t13 = gm_l1;
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_closer_fus0off(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_closer_fus0off F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 14u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&t2));
    uint64_t t4 = (uint64_t)t3;
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)gm_ctnmpp4ogi4) + (uintptr_t)t4 * 1));
    F.ret = t5;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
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
inline __attribute__((aligned(4))) gm_cskjv6t053tkje gm_f_current_char_ctktsl2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_current_char_ctktsl2 F;
    void * gm_l0; /* lx */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)t2) + 8));
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
    gm_tb31k5l794t7p t6 = GM_CONV(gm_tb31k5l794t7p, gm_f_decode_jrk6b03(t3, t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cskjv6t053tkje, F.ret);
gm_fprop:
    return GM_CONV(gm_cskjv6t053tkje, F.ret);
}
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 60, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 40), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 48), ((uint64_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 56), ((uint32_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 60, 0);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 40), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 48), ((uint64_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t2792tsg5eg72 *)gm_out) + 56), ((uint32_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_1th396a F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 184)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3pd55t2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3pd55t2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_hc7thq6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_hc7thq6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jbu9fo3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jbu9fo3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_error_p5r0d56 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    gm_b16_8 gm_l3; /* message */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 32));
    void * t4 = gm_l0;
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    gm_tl874t2atnlh3 t7 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t4, t5, t6));
    gm_b16_8 t8 = gm_l3;
    gm_b0_1 t9 = gm_f_report_eardf07((void *)NULL, cx, NULL, t3, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_error_p5r0d56 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    gm_b16_8 gm_l3; /* message */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 32));
    void * t4 = gm_l0;
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    gm_tl874t2atnlh3 t7 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t4, t5, t6));
    gm_b16_8 t8 = gm_l3;
    gm_b0_1 t9 = gm_f_report_eardf07_s3ehn79((void *)NULL, cx, NULL, t3, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_error_p5r0d56 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    gm_b16_8 gm_l3; /* message */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 32));
    void * t4 = gm_l0;
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    gm_tl874t2atnlh3 t7 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t4, t5, t6));
    gm_b16_8 t8 = gm_l3;
    gm_b0_1 t9 = gm_f_report_eardf07_s8bq5vr((void *)NULL, cx, NULL, t3, t7, t8);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_error_p5r0d56 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    gm_b16_8 gm_l3; /* message */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 32));
    void * t4 = gm_l0;
    uint64_t t5 = gm_l1;
    uint64_t t6 = gm_l2;
    gm_tl874t2atnlh3 t7 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t4, t5, t6));
    gm_b16_8 t8 = gm_l3;
    gm_b0_1 t9 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t3, t7, t8);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7a5f58b F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8cr606ter6p9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllcp8fo2sqc1r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7a5f58b F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8cr606ter6p9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s3ehn79((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllcp8fo2sqc1r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7a5f58b F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8cr606ter6p9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllcp8fo2sqc1r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7a5f58b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7a5f58b F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8cr606ter6p9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(38));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpllcp8fo2sqc1r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_d7osfot F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr4vl7ov3g7t6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1bno78mc58dl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_d7osfot F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr4vl7ov3g7t6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1bno78mc58dl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_d7osfot F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr4vl7ov3g7t6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1bno78mc58dl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d7osfot_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_d7osfot F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr4vl7ov3g7t6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1bno78mc58dl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_daod35i F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_setftr5leknrn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgan4klju39em), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_daod35i F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_setftr5leknrn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgan4klju39em), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_daod35i F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_setftr5leknrn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgan4klju39em), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_daod35i_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_daod35i F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_setftr5leknrn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(22));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgan4klju39em), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dsta2ql F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dsta2ql F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_s3ehn79((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dsta2ql F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dsta2ql_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_dsta2ql F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb2k9e71jsraf));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplfqr816g9de0k), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fuvjr35 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp02l2e4viomq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav4294nbj9c7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fuvjr35 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp02l2e4viomq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav4294nbj9c7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fuvjr35 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp02l2e4viomq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav4294nbj9c7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fuvjr35_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fuvjr35 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp02l2e4viomq));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplav4294nbj9c7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g637ghi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj8ptihcm0srb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(50));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8tsq846c0lj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g637ghi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj8ptihcm0srb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(50));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s3ehn79((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8tsq846c0lj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g637ghi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj8ptihcm0srb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(50));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8tsq846c0lj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g637ghi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_g637ghi F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sj8ptihcm0srb));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(50));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplv8tsq846c0lj), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_i801868 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd25v201ev3d4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsrr2cfplv9ff), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_i801868 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd25v201ev3d4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_ncqd055_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsrr2cfplv9ff), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_i801868 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd25v201ev3d4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_ncqd055_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsrr2cfplv9ff), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i801868_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_i801868 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sd25v201ev3d4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsrr2cfplv9ff), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ooibcq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf50oc24o4dhk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk6g6bjh5rkat), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ooibcq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf50oc24o4dhk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk6g6bjh5rkat), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ooibcq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf50oc24o4dhk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk6g6bjh5rkat), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ooibcq2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf50oc24o4dhk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk6g6bjh5rkat), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41_s3ehn79((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pscs6r9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_pscs6r9 F;
    gm_tommf4j9upomc gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrmke0a8tkf0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(119));
    gm_b16_8 t3 = gm_f_format_dq6oc41_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tommf4j9upomc *)((uint8_t *)a0)), ((void *)&gm_tplvvic2bq8a97l), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_t32jdqr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn1puqmdafub0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla4jdv6pnguh4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_t32jdqr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn1puqmdafub0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla4jdv6pnguh4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_t32jdqr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn1puqmdafub0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla4jdv6pnguh4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t32jdqr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_t32jdqr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sn1puqmdafub0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpla4jdv6pnguh4), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_t4ivgd1 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0irgfjsc3pat));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(75));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhphg08jcb4qr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_t4ivgd1 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0irgfjsc3pat));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(75));
    gm_b16_8 t4 = gm_f_format_ncqd055_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhphg08jcb4qr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_t4ivgd1 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0irgfjsc3pat));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(75));
    gm_b16_8 t4 = gm_f_format_ncqd055_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhphg08jcb4qr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t4ivgd1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_t4ivgd1 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s0irgfjsc3pat));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(75));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhphg08jcb4qr), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_errors_if7ai0m F;
    void * gm_l0; /* ds */
    GM_STACK_CHECK_SHALLOW(&F, 27u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 40));
    uint8_t t4 = (t3 > ((uint64_t)0ULL));
    F.ret = t4;
    goto gm_fret;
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_ascii_space_t2ltvst(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_ascii_space_t2ltvst F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    gm_tb1msgo1fu1n3 t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)32ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 1), ((uint8_t)9ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 2), ((uint8_t)10ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 3), ((uint8_t)12ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 4), ((uint8_t)13ULL));
    uint8_t t4 = 0;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 0, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 1, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 2, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 3, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 4, ((uint8_t *)&t2))) t4 = 1;
    uint8_t t5 = (uint8_t)(t4);
    F.ret = t5;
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
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_lex_dc8mbmf F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        void * t4 = gm_l2;
        gm_tmedovnrnumn6 t5;
        gm_f_new_lexer_dm12g12((void *)&t5, (void *)NULL, cx, NULL, t2, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t5;
    }
    {
        void * t6 = (void *)((uint8_t *)&F.l3);
        gm_f_run_v26is74((void *)&(*(gm_tr8dvlu9ik4gj *)gm_out), (void *)NULL, cx, NULL, t6);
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
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_lex_dc8mbmf F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        void * t4 = gm_l2;
        gm_tmedovnrnumn6 t5;
        gm_f_new_lexer_dm12g12_s3ehn79((void *)&t5, (void *)NULL, cx, NULL, t2, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t5;
    }
    {
        void * t6 = (void *)((uint8_t *)&F.l3);
        gm_f_run_v26is74_s3ehn79((void *)&(*(gm_tr8dvlu9ik4gj *)gm_out), (void *)NULL, cx, NULL, t6);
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
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_lex_dc8mbmf F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        void * t4 = gm_l2;
        gm_tmedovnrnumn6 t5;
        gm_f_new_lexer_dm12g12_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL, t2, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t5;
    }
    {
        void * t6 = (void *)((uint8_t *)&F.l3);
        gm_f_run_v26is74_s8bq5vr((void *)&(*(gm_tr8dvlu9ik4gj *)gm_out), (void *)NULL, cx, NULL, t6);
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
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_lex_dc8mbmf F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        void * t4 = gm_l2;
        gm_tmedovnrnumn6 t5;
        gm_f_new_lexer_dm12g12_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, t2, t3, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t5;
    }
    {
        void * t6 = (void *)((uint8_t *)&F.l3);
        gm_f_run_v26is74_sso7d0d((void *)&(*(gm_tr8dvlu9ik4gj *)gm_out), (void *)NULL, cx, NULL, t6);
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
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_2iogcnb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3pd55t2();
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
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_2iogcnb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3pd55t2();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_2iogcnb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3pd55t2();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_2iogcnb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_2iogcnb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3pd55t2();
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
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5o6u5a9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hc7thq6();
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
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5o6u5a9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hc7thq6();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5o6u5a9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hc7thq6();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_5o6u5a9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5o6u5a9 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_hc7thq6();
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_go2qg0b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_d914i5u();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lpokg1m F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qbupbr6();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lpokg1m F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qbupbr6();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_lpokg1m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_lpokg1m F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qbupbr6();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lone_cr_ktb0jvm F;
    void * gm_l0; /* lx */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 24));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 24));
    uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)1ULL), &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 170, 22);
    uint64_t t9 = r7;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
    gm_b0_1 t11 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t2, t4, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = gm_l0;
    void * t13 = gm_l0;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 24));
    uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 171, 5);
    uint64_t t17 = r15;
    GM_ST(uint64_t, (((uint8_t *)t12) + 24), t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lone_cr_ktb0jvm F;
    void * gm_l0; /* lx */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 24));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 24));
    uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)1ULL), &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 170, 22);
    uint64_t t9 = r7;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
    gm_b0_1 t11 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t2, t4, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = gm_l0;
    void * t13 = gm_l0;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 24));
    uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 171, 5);
    uint64_t t17 = r15;
    GM_ST(uint64_t, (((uint8_t *)t12) + 24), t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lone_cr_ktb0jvm F;
    void * gm_l0; /* lx */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 24));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 24));
    uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)1ULL), &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 170, 22);
    uint64_t t9 = r7;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
    gm_b0_1 t11 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t2, t4, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = gm_l0;
    void * t13 = gm_l0;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 24));
    uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 171, 5);
    uint64_t t17 = r15;
    GM_ST(uint64_t, (((uint8_t *)t12) + 24), t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lone_cr_ktb0jvm F;
    void * gm_l0; /* lx */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 24));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 24));
    uint64_t r7; bool o8 = __builtin_add_overflow(t6, ((uint64_t)1ULL), &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 170, 22);
    uint64_t t9 = r7;
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
    gm_b0_1 t11 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t2, t4, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t12 = gm_l0;
    void * t13 = gm_l0;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 24));
    uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 171, 5);
    uint64_t t17 = r15;
    GM_ST(uint64_t, (((uint8_t *)t12) + 24), t17);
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
inline __attribute__((aligned(4))) gm_te0mgnjdphs16 gm_f_one_or_two_lava5tu(uint8_t a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_one_or_two_lava5tu F;
    uint8_t gm_l0; /* two */
    gm_t9qkh0rsooc8d gm_l1; /* long */
    gm_t9qkh0rsooc8d gm_l2; /* short */
    GM_STACK_CHECK_SHALLOW(&F, 102u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_te0mgnjdphs16 gm_l3;
    uint8_t t2 = gm_l0;
    if (t2) {
        gm_t9qkh0rsooc8d t3 = gm_l1;
        gm_te0mgnjdphs16 t4;
        GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t4 + 0), t3);
        GM_ST(uint64_t, ((uint8_t *)&t4 + 8), ((uint64_t)2ULL));
        gm_l3 = t4;
    } else {
        gm_t9qkh0rsooc8d t5 = gm_l2;
        gm_te0mgnjdphs16 t6;
        GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t6 + 0), t5);
        GM_ST(uint64_t, ((uint8_t *)&t6 + 8), ((uint64_t)1ULL));
        gm_l3 = t6;
    }
    gm_te0mgnjdphs16 t7 = gm_l3;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_opener_8hqhoc3(gm_t9qkh0rsooc8d a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_opener_8hqhoc3 F;
    gm_t9qkh0rsooc8d gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 14u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)&t2));
    uint64_t t4 = (uint64_t)t3;
    gm_t9qkh0rsooc8d t5 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)gm_c6kn01arktm) + (uintptr_t)t4 * 1));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_72bostn(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_peek_72bostn F;
    void * gm_l0; /* lx */
    GM_STACK_CHECK_SHALLOW(&F, 62u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 24));
    uint8_t t7 = (t6 < t4);
    if (t7) {
        uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t6 * 1));
        gm_tqs5p4n2tq19v t9;
        GM_ST(uint8_t, ((uint8_t *)&t9), t8);
        ((uint8_t *)&t9)[1] = 1;
        gm_l1 = t9;
    } else {
        gm_tqs5p4n2tq19v t10;
        memset(&t10, 0, sizeof t10);
        gm_l1 = t10;
    }
    gm_tqs5p4n2tq19v t11 = gm_l1;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_at_74p8lkq(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_peek_at_74p8lkq F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 24));
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_add_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 125, 64);
    uint64_t t10 = r8;
    uint8_t t11 = (t10 < t4);
    if (t11) {
        uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t10 * 1));
        gm_tqs5p4n2tq19v t13;
        GM_ST(uint8_t, ((uint8_t *)&t13), t12);
        ((uint8_t *)&t13)[1] = 1;
        gm_l2 = t13;
    } else {
        gm_tqs5p4n2tq19v t14;
        memset(&t14, 0, sizeof t14);
        gm_l2 = t14;
    }
    gm_tqs5p4n2tq19v t15 = gm_l2;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_1q0s3gu(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_1q0s3gu F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t2eb59dvglnle gm_l2; /* x */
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
        memset(&(*(gm_tu1ap1uj3psaf *)gm_out), 0, sizeof (*(gm_tu1ap1uj3psaf *)gm_out));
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
    gm_t2eb59dvglnle t14 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t7) + (uintptr_t)t13 * 16));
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
    gm_t2eb59dvglnle t28 = gm_l2;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tu1ap1uj3psaf *)gm_out) + 17, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tu1ap1uj3psaf *)gm_out) + 18, 0);
    GM_ST(gm_t2eb59dvglnle, ((uint8_t *)&(*(gm_tu1ap1uj3psaf *)gm_out)), t28);
    ((uint8_t *)&(*(gm_tu1ap1uj3psaf *)gm_out))[16] = 1;
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_2onqfca_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_kiclmcn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_kiclmcn F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jbu9fo3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8skjmj4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o6f0em6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hc7thq6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_13c41om((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o6f0em6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hc7thq6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_13c41om_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o6f0em6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hc7thq6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_13c41om_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o6f0em6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o6f0em6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_hc7thq6();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_13c41om_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_bnsp8p9_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_bnsp8p9_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pnf14h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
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
        gm_b0_1 t11 = gm_f_regrow_bnsp8p9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1) {
    struct gm_fr_push_vs3f95a F;
    void * gm_l0; /* l */
    gm_t2eb59dvglnle gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3pd55t2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ci9rduq((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t2eb59dvglnle t15 = gm_l1;
    GM_ST(gm_t2eb59dvglnle, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1) {
    struct gm_fr_push_vs3f95a F;
    void * gm_l0; /* l */
    gm_t2eb59dvglnle gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3pd55t2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ci9rduq_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t2eb59dvglnle t15 = gm_l1;
    GM_ST(gm_t2eb59dvglnle, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1) {
    struct gm_fr_push_vs3f95a F;
    void * gm_l0; /* l */
    gm_t2eb59dvglnle gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3pd55t2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ci9rduq_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t2eb59dvglnle t15 = gm_l1;
    GM_ST(gm_t2eb59dvglnle, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vs3f95a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2eb59dvglnle a1) {
    struct gm_fr_push_vs3f95a F;
    void * gm_l0; /* l */
    gm_t2eb59dvglnle gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3pd55t2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ci9rduq_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t2eb59dvglnle t15 = gm_l1;
    GM_ST(gm_t2eb59dvglnle, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_13c41om F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_13c41om F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_13c41om F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)40ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_13c41om_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_13c41om F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)4ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8skjmj4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8skjmj4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_bnsp8p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ci9rduq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ci9rduq F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ci9rduq F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ci9rduq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ci9rduq F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_f_error_s6hn871_s3ehn79((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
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
    gm_f_error_s6hn871_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b0_1 t6 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_i65s8oj F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_qbupbr6();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_bnsp8p9((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_i65s8oj F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_qbupbr6();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_bnsp8p9_s3ehn79((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_i65s8oj F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_qbupbr6();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_bnsp8p9_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_i65s8oj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_reserve_i65s8oj F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* extra */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 129u);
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
    if (o8) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 23, 8);
    uint64_t t10 = r7;
    uint64_t t11 = gm_l1;
    uint8_t t12 = (t10 >= t11);
    if (t12) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint64_t t14 = gm_l1;
    gm_b16_8 t15 = gm_f_empty_slice_qbupbr6();
    gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
    gm_b0_1 t17 = gm_f_regrow_bnsp8p9_sso7d0d((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_64igq5o(uint32_t a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_64igq5o F;
    uint32_t gm_l0; /* file */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t2 = gm_l0;
    uint64_t t3 = gm_l1;
    if (!((uint64_t)(t3) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcv1nri2247d2r, 18, 77);
    uint32_t t4 = (uint32_t)t3;
    uint64_t t5 = gm_l2;
    if (!((uint64_t)(t5) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcv1nri2247d2r, 18, 93);
    uint32_t t6 = (uint32_t)t5;
    gm_tl874t2atnlh3 t7;
    GM_ST(uint32_t, ((uint8_t *)&t7 + 0), t2);
    GM_ST(uint32_t, ((uint8_t *)&t7 + 4), t4);
    GM_ST(uint32_t, ((uint8_t *)&t7 + 8), t6);
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_tg7cev6(void * a0, uint64_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_tg7cev6 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* hi */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    uint64_t t4 = gm_l1;
    uint64_t t5 = gm_l2;
    gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_64igq5o(t3, t4, t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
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
inline __attribute__((aligned(4))) void gm_f_truncate_h4ov51t(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_h4ov51t F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_backtick_run_l95fb09(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_backtick_run_l95fb09 F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 139u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t5 = gm_l1;
    gm_l2 = t5;
    {
        for (;;) {
            uint64_t t6 = gm_l2;
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t8 = (t6 < t7);
            if (!t8) {
                goto gm_lb1;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint64_t t11 = gm_l2;
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t9) + (uintptr_t)t11 * 1));
            uint8_t t13 = ((t12 == ((uint8_t)96ULL)));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l2;
                uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
                if (o16) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 633, 39);
                uint64_t t17 = r15;
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t18 = gm_l2;
    uint64_t t19 = gm_l1;
    uint64_t x22 = t18;
    uint64_t r20 = (uint64_t)(x22 - t19); bool o21 = r20 > x22;
    if (o21) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 634, 5);
    uint64_t t23 = r20;
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_block_comment_fvce7qt F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* i */
    int32_t gm_l3; /* depth */
    uint8_t gm_l4; /* b */
    gm_tqs5p4n2tq19v gm_l5; /* next */
    GM_STACK_CHECK(&F, 421u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    gm_l1 = t12;
    uint64_t t13 = gm_l1;
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)2ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 203, 10);
    uint64_t t16 = r14;
    gm_l2 = t16;
    gm_l3 = ((int32_t)1LL);
    {
        for (;;) {
            int32_t t17 = gm_l3;
            uint8_t t18 = (t17 > ((int32_t)0LL));
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                uint64_t t20 = gm_l2;
                gm_tqs5p4n2tq19v t21 = gm_f_byte_b4v8vul(t19, t20);
                gm_l6 = t21;
                uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t22) {
                    uint8_t t23 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l4 = t23;
                } else {
                    void * t24 = gm_l0;
                    uint64_t t25 = gm_l1;
                    uint64_t t26 = gm_l1;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)2ULL), &r27);
                    if (o28) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 207, 26);
                    uint64_t t29 = r27;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s5t1b3eks758h));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(26));
                    gm_b0_1 t31 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t24, t25, t29, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                void * t32 = gm_l0;
                uint64_t t33 = gm_l2;
                uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 210, 25);
                uint64_t t36 = r34;
                gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                gm_l5 = t37;
                {
                    {
                        uint8_t t38 = gm_l4;
                        uint8_t t39 = ((t38 == ((uint8_t)47ULL)));
                        if (!t39) {
                            goto gm_lb5;
                        }
                        gm_tqs5p4n2tq19v t40 = gm_l5;
                        gm_tqs5p4n2tq19v t41;
                        GM_ST(uint8_t, ((uint8_t *)&t41), ((uint8_t)42ULL));
                        ((uint8_t *)&t41)[1] = 1;
                        uint8_t t42 = (gm_eqb44cb3cf1n(((uint8_t *)&t40), ((uint8_t *)&t41)));
                        if (!t42) {
                            goto gm_lb5;
                        }
                        int32_t t43 = gm_l3;
                        int32_t r44; bool o45 = __builtin_add_overflow(t43, ((int32_t)1LL), &r44);
                        if (o45) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 212, 13);
                        int32_t t46 = r44;
                        gm_l3 = t46;
                        uint64_t t47 = gm_l2;
                        uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)2ULL), &r48);
                        if (o49) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 213, 13);
                        uint64_t t50 = r48;
                        gm_l2 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            uint8_t t51 = gm_l4;
                            uint8_t t52 = ((t51 == ((uint8_t)42ULL)));
                            if (!t52) {
                                goto gm_lb7;
                            }
                            gm_tqs5p4n2tq19v t53 = gm_l5;
                            gm_tqs5p4n2tq19v t54;
                            GM_ST(uint8_t, ((uint8_t *)&t54), ((uint8_t)47ULL));
                            ((uint8_t *)&t54)[1] = 1;
                            uint8_t t55 = (gm_eqb44cb3cf1n(((uint8_t *)&t53), ((uint8_t *)&t54)));
                            if (!t55) {
                                goto gm_lb7;
                            }
                            int32_t t56 = gm_l3;
                            int32_t r57; bool o58 = __builtin_sub_overflow(t56, ((int32_t)1LL), &r57);
                            if (o58) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 215, 13);
                            int32_t t59 = r57;
                            gm_l3 = t59;
                            uint64_t t60 = gm_l2;
                            uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)2ULL), &r61);
                            if (o62) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 216, 13);
                            uint64_t t63 = r61;
                            gm_l2 = t63;
                            goto gm_lb6;
                        }
gm_lb7:;
                        uint8_t t64 = gm_l4;
                        uint8_t t65 = ((t64 == ((uint8_t)10ULL)));
                        if (t65) {
                            void * t66 = gm_l0;
                            void * t67 = (void *)(((uint8_t *)t66) + 184);
                            uint64_t t68 = gm_l2;
                            if (!((uint64_t)(t68) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 218, 34);
                            uint32_t t69 = (uint32_t)t68;
                            gm_b0_1 t70 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t67, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t71 = gm_l2;
                            uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                            if (o73) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 219, 13);
                            uint64_t t74 = r72;
                            gm_l2 = t74;
                        } else {
                            {
                                {
                                    uint8_t t75 = gm_l4;
                                    uint8_t t76 = ((t75 == ((uint8_t)13ULL)));
                                    if (!t76) {
                                        goto gm_lb9;
                                    }
                                    gm_tqs5p4n2tq19v t77 = gm_l5;
                                    gm_tqs5p4n2tq19v t78;
                                    GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)10ULL));
                                    ((uint8_t *)&t78)[1] = 1;
                                    uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
                                    if (!t79) {
                                        goto gm_lb9;
                                    }
                                    void * t80 = gm_l0;
                                    void * t81 = (void *)(((uint8_t *)t80) + 184);
                                    uint64_t t82 = gm_l2;
                                    if (!((uint64_t)(t82) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 221, 34);
                                    uint32_t t83 = (uint32_t)t82;
                                    gm_b0_1 t84 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t81, t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t85 = gm_l2;
                                    uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)2ULL), &r86);
                                    if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 222, 13);
                                    uint64_t t88 = r86;
                                    gm_l2 = t88;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                uint8_t t89 = gm_l4;
                                uint8_t t90 = ((t89 == ((uint8_t)13ULL)));
                                if (t90) {
                                    void * t91 = gm_l0;
                                    uint64_t t92 = gm_l2;
                                    uint64_t t93 = gm_l2;
                                    uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                                    if (o95) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 224, 25);
                                    uint64_t t96 = r94;
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                                    gm_b0_1 t98 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t91, t92, t96, t97);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t99 = gm_l2;
                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                                    if (o101) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 225, 13);
                                    uint64_t t102 = r100;
                                    gm_l2 = t102;
                                } else {
                                    uint64_t t103 = gm_l2;
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                                    if (o105) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 227, 13);
                                    uint64_t t106 = r104;
                                    gm_l2 = t106;
                                }
                            }
gm_lb8:;
                        }
                    }
gm_lb6:;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t107 = gm_l0;
    uint64_t t108 = gm_l2;
    GM_ST(uint64_t, (((uint8_t *)t107) + 24), t108);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_block_comment_fvce7qt F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* i */
    int32_t gm_l3; /* depth */
    uint8_t gm_l4; /* b */
    gm_tqs5p4n2tq19v gm_l5; /* next */
    GM_STACK_CHECK(&F, 421u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    gm_l1 = t12;
    uint64_t t13 = gm_l1;
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)2ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 203, 10);
    uint64_t t16 = r14;
    gm_l2 = t16;
    gm_l3 = ((int32_t)1LL);
    {
        for (;;) {
            int32_t t17 = gm_l3;
            uint8_t t18 = (t17 > ((int32_t)0LL));
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                uint64_t t20 = gm_l2;
                gm_tqs5p4n2tq19v t21 = gm_f_byte_b4v8vul(t19, t20);
                gm_l6 = t21;
                uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t22) {
                    uint8_t t23 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l4 = t23;
                } else {
                    void * t24 = gm_l0;
                    uint64_t t25 = gm_l1;
                    uint64_t t26 = gm_l1;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)2ULL), &r27);
                    if (o28) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 207, 26);
                    uint64_t t29 = r27;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s5t1b3eks758h));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(26));
                    gm_b0_1 t31 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t24, t25, t29, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                void * t32 = gm_l0;
                uint64_t t33 = gm_l2;
                uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 210, 25);
                uint64_t t36 = r34;
                gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                gm_l5 = t37;
                {
                    {
                        uint8_t t38 = gm_l4;
                        uint8_t t39 = ((t38 == ((uint8_t)47ULL)));
                        if (!t39) {
                            goto gm_lb5;
                        }
                        gm_tqs5p4n2tq19v t40 = gm_l5;
                        gm_tqs5p4n2tq19v t41;
                        GM_ST(uint8_t, ((uint8_t *)&t41), ((uint8_t)42ULL));
                        ((uint8_t *)&t41)[1] = 1;
                        uint8_t t42 = (gm_eqb44cb3cf1n(((uint8_t *)&t40), ((uint8_t *)&t41)));
                        if (!t42) {
                            goto gm_lb5;
                        }
                        int32_t t43 = gm_l3;
                        int32_t r44; bool o45 = __builtin_add_overflow(t43, ((int32_t)1LL), &r44);
                        if (o45) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 212, 13);
                        int32_t t46 = r44;
                        gm_l3 = t46;
                        uint64_t t47 = gm_l2;
                        uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)2ULL), &r48);
                        if (o49) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 213, 13);
                        uint64_t t50 = r48;
                        gm_l2 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            uint8_t t51 = gm_l4;
                            uint8_t t52 = ((t51 == ((uint8_t)42ULL)));
                            if (!t52) {
                                goto gm_lb7;
                            }
                            gm_tqs5p4n2tq19v t53 = gm_l5;
                            gm_tqs5p4n2tq19v t54;
                            GM_ST(uint8_t, ((uint8_t *)&t54), ((uint8_t)47ULL));
                            ((uint8_t *)&t54)[1] = 1;
                            uint8_t t55 = (gm_eqb44cb3cf1n(((uint8_t *)&t53), ((uint8_t *)&t54)));
                            if (!t55) {
                                goto gm_lb7;
                            }
                            int32_t t56 = gm_l3;
                            int32_t r57; bool o58 = __builtin_sub_overflow(t56, ((int32_t)1LL), &r57);
                            if (o58) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 215, 13);
                            int32_t t59 = r57;
                            gm_l3 = t59;
                            uint64_t t60 = gm_l2;
                            uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)2ULL), &r61);
                            if (o62) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 216, 13);
                            uint64_t t63 = r61;
                            gm_l2 = t63;
                            goto gm_lb6;
                        }
gm_lb7:;
                        uint8_t t64 = gm_l4;
                        uint8_t t65 = ((t64 == ((uint8_t)10ULL)));
                        if (t65) {
                            void * t66 = gm_l0;
                            void * t67 = (void *)(((uint8_t *)t66) + 184);
                            uint64_t t68 = gm_l2;
                            if (!((uint64_t)(t68) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 218, 34);
                            uint32_t t69 = (uint32_t)t68;
                            gm_b0_1 t70 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t67, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t71 = gm_l2;
                            uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                            if (o73) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 219, 13);
                            uint64_t t74 = r72;
                            gm_l2 = t74;
                        } else {
                            {
                                {
                                    uint8_t t75 = gm_l4;
                                    uint8_t t76 = ((t75 == ((uint8_t)13ULL)));
                                    if (!t76) {
                                        goto gm_lb9;
                                    }
                                    gm_tqs5p4n2tq19v t77 = gm_l5;
                                    gm_tqs5p4n2tq19v t78;
                                    GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)10ULL));
                                    ((uint8_t *)&t78)[1] = 1;
                                    uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
                                    if (!t79) {
                                        goto gm_lb9;
                                    }
                                    void * t80 = gm_l0;
                                    void * t81 = (void *)(((uint8_t *)t80) + 184);
                                    uint64_t t82 = gm_l2;
                                    if (!((uint64_t)(t82) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 221, 34);
                                    uint32_t t83 = (uint32_t)t82;
                                    gm_b0_1 t84 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t81, t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t85 = gm_l2;
                                    uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)2ULL), &r86);
                                    if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 222, 13);
                                    uint64_t t88 = r86;
                                    gm_l2 = t88;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                uint8_t t89 = gm_l4;
                                uint8_t t90 = ((t89 == ((uint8_t)13ULL)));
                                if (t90) {
                                    void * t91 = gm_l0;
                                    uint64_t t92 = gm_l2;
                                    uint64_t t93 = gm_l2;
                                    uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                                    if (o95) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 224, 25);
                                    uint64_t t96 = r94;
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                                    gm_b0_1 t98 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t91, t92, t96, t97);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t99 = gm_l2;
                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                                    if (o101) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 225, 13);
                                    uint64_t t102 = r100;
                                    gm_l2 = t102;
                                } else {
                                    uint64_t t103 = gm_l2;
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                                    if (o105) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 227, 13);
                                    uint64_t t106 = r104;
                                    gm_l2 = t106;
                                }
                            }
gm_lb8:;
                        }
                    }
gm_lb6:;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t107 = gm_l0;
    uint64_t t108 = gm_l2;
    GM_ST(uint64_t, (((uint8_t *)t107) + 24), t108);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_block_comment_fvce7qt F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* i */
    int32_t gm_l3; /* depth */
    uint8_t gm_l4; /* b */
    gm_tqs5p4n2tq19v gm_l5; /* next */
    GM_STACK_CHECK(&F, 421u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    gm_l1 = t12;
    uint64_t t13 = gm_l1;
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)2ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 203, 10);
    uint64_t t16 = r14;
    gm_l2 = t16;
    gm_l3 = ((int32_t)1LL);
    {
        for (;;) {
            int32_t t17 = gm_l3;
            uint8_t t18 = (t17 > ((int32_t)0LL));
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                uint64_t t20 = gm_l2;
                gm_tqs5p4n2tq19v t21 = gm_f_byte_b4v8vul(t19, t20);
                gm_l6 = t21;
                uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t22) {
                    uint8_t t23 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l4 = t23;
                } else {
                    void * t24 = gm_l0;
                    uint64_t t25 = gm_l1;
                    uint64_t t26 = gm_l1;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)2ULL), &r27);
                    if (o28) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 207, 26);
                    uint64_t t29 = r27;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s5t1b3eks758h));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(26));
                    gm_b0_1 t31 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t24, t25, t29, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                void * t32 = gm_l0;
                uint64_t t33 = gm_l2;
                uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 210, 25);
                uint64_t t36 = r34;
                gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                gm_l5 = t37;
                {
                    {
                        uint8_t t38 = gm_l4;
                        uint8_t t39 = ((t38 == ((uint8_t)47ULL)));
                        if (!t39) {
                            goto gm_lb5;
                        }
                        gm_tqs5p4n2tq19v t40 = gm_l5;
                        gm_tqs5p4n2tq19v t41;
                        GM_ST(uint8_t, ((uint8_t *)&t41), ((uint8_t)42ULL));
                        ((uint8_t *)&t41)[1] = 1;
                        uint8_t t42 = (gm_eqb44cb3cf1n(((uint8_t *)&t40), ((uint8_t *)&t41)));
                        if (!t42) {
                            goto gm_lb5;
                        }
                        int32_t t43 = gm_l3;
                        int32_t r44; bool o45 = __builtin_add_overflow(t43, ((int32_t)1LL), &r44);
                        if (o45) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 212, 13);
                        int32_t t46 = r44;
                        gm_l3 = t46;
                        uint64_t t47 = gm_l2;
                        uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)2ULL), &r48);
                        if (o49) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 213, 13);
                        uint64_t t50 = r48;
                        gm_l2 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            uint8_t t51 = gm_l4;
                            uint8_t t52 = ((t51 == ((uint8_t)42ULL)));
                            if (!t52) {
                                goto gm_lb7;
                            }
                            gm_tqs5p4n2tq19v t53 = gm_l5;
                            gm_tqs5p4n2tq19v t54;
                            GM_ST(uint8_t, ((uint8_t *)&t54), ((uint8_t)47ULL));
                            ((uint8_t *)&t54)[1] = 1;
                            uint8_t t55 = (gm_eqb44cb3cf1n(((uint8_t *)&t53), ((uint8_t *)&t54)));
                            if (!t55) {
                                goto gm_lb7;
                            }
                            int32_t t56 = gm_l3;
                            int32_t r57; bool o58 = __builtin_sub_overflow(t56, ((int32_t)1LL), &r57);
                            if (o58) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 215, 13);
                            int32_t t59 = r57;
                            gm_l3 = t59;
                            uint64_t t60 = gm_l2;
                            uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)2ULL), &r61);
                            if (o62) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 216, 13);
                            uint64_t t63 = r61;
                            gm_l2 = t63;
                            goto gm_lb6;
                        }
gm_lb7:;
                        uint8_t t64 = gm_l4;
                        uint8_t t65 = ((t64 == ((uint8_t)10ULL)));
                        if (t65) {
                            void * t66 = gm_l0;
                            void * t67 = (void *)(((uint8_t *)t66) + 184);
                            uint64_t t68 = gm_l2;
                            if (!((uint64_t)(t68) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 218, 34);
                            uint32_t t69 = (uint32_t)t68;
                            gm_b0_1 t70 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t67, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t71 = gm_l2;
                            uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                            if (o73) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 219, 13);
                            uint64_t t74 = r72;
                            gm_l2 = t74;
                        } else {
                            {
                                {
                                    uint8_t t75 = gm_l4;
                                    uint8_t t76 = ((t75 == ((uint8_t)13ULL)));
                                    if (!t76) {
                                        goto gm_lb9;
                                    }
                                    gm_tqs5p4n2tq19v t77 = gm_l5;
                                    gm_tqs5p4n2tq19v t78;
                                    GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)10ULL));
                                    ((uint8_t *)&t78)[1] = 1;
                                    uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
                                    if (!t79) {
                                        goto gm_lb9;
                                    }
                                    void * t80 = gm_l0;
                                    void * t81 = (void *)(((uint8_t *)t80) + 184);
                                    uint64_t t82 = gm_l2;
                                    if (!((uint64_t)(t82) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 221, 34);
                                    uint32_t t83 = (uint32_t)t82;
                                    gm_b0_1 t84 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t81, t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t85 = gm_l2;
                                    uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)2ULL), &r86);
                                    if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 222, 13);
                                    uint64_t t88 = r86;
                                    gm_l2 = t88;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                uint8_t t89 = gm_l4;
                                uint8_t t90 = ((t89 == ((uint8_t)13ULL)));
                                if (t90) {
                                    void * t91 = gm_l0;
                                    uint64_t t92 = gm_l2;
                                    uint64_t t93 = gm_l2;
                                    uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                                    if (o95) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 224, 25);
                                    uint64_t t96 = r94;
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                                    gm_b0_1 t98 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t91, t92, t96, t97);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t99 = gm_l2;
                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                                    if (o101) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 225, 13);
                                    uint64_t t102 = r100;
                                    gm_l2 = t102;
                                } else {
                                    uint64_t t103 = gm_l2;
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                                    if (o105) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 227, 13);
                                    uint64_t t106 = r104;
                                    gm_l2 = t106;
                                }
                            }
gm_lb8:;
                        }
                    }
gm_lb6:;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t107 = gm_l0;
    uint64_t t108 = gm_l2;
    GM_ST(uint64_t, (((uint8_t *)t107) + 24), t108);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_comment_fvce7qt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_block_comment_fvce7qt F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* i */
    int32_t gm_l3; /* depth */
    uint8_t gm_l4; /* b */
    gm_tqs5p4n2tq19v gm_l5; /* next */
    GM_STACK_CHECK(&F, 421u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    gm_l1 = t12;
    uint64_t t13 = gm_l1;
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)2ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 203, 10);
    uint64_t t16 = r14;
    gm_l2 = t16;
    gm_l3 = ((int32_t)1LL);
    {
        for (;;) {
            int32_t t17 = gm_l3;
            uint8_t t18 = (t17 > ((int32_t)0LL));
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                uint64_t t20 = gm_l2;
                gm_tqs5p4n2tq19v t21 = gm_f_byte_b4v8vul(t19, t20);
                gm_l6 = t21;
                uint8_t t22 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t22) {
                    uint8_t t23 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l4 = t23;
                } else {
                    void * t24 = gm_l0;
                    uint64_t t25 = gm_l1;
                    uint64_t t26 = gm_l1;
                    uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)2ULL), &r27);
                    if (o28) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 207, 26);
                    uint64_t t29 = r27;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(gm_s5t1b3eks758h));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(26));
                    gm_b0_1 t31 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t24, t25, t29, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                void * t32 = gm_l0;
                uint64_t t33 = gm_l2;
                uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 210, 25);
                uint64_t t36 = r34;
                gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                gm_l5 = t37;
                {
                    {
                        uint8_t t38 = gm_l4;
                        uint8_t t39 = ((t38 == ((uint8_t)47ULL)));
                        if (!t39) {
                            goto gm_lb5;
                        }
                        gm_tqs5p4n2tq19v t40 = gm_l5;
                        gm_tqs5p4n2tq19v t41;
                        GM_ST(uint8_t, ((uint8_t *)&t41), ((uint8_t)42ULL));
                        ((uint8_t *)&t41)[1] = 1;
                        uint8_t t42 = (gm_eqb44cb3cf1n(((uint8_t *)&t40), ((uint8_t *)&t41)));
                        if (!t42) {
                            goto gm_lb5;
                        }
                        int32_t t43 = gm_l3;
                        int32_t r44; bool o45 = __builtin_add_overflow(t43, ((int32_t)1LL), &r44);
                        if (o45) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 212, 13);
                        int32_t t46 = r44;
                        gm_l3 = t46;
                        uint64_t t47 = gm_l2;
                        uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)2ULL), &r48);
                        if (o49) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 213, 13);
                        uint64_t t50 = r48;
                        gm_l2 = t50;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            uint8_t t51 = gm_l4;
                            uint8_t t52 = ((t51 == ((uint8_t)42ULL)));
                            if (!t52) {
                                goto gm_lb7;
                            }
                            gm_tqs5p4n2tq19v t53 = gm_l5;
                            gm_tqs5p4n2tq19v t54;
                            GM_ST(uint8_t, ((uint8_t *)&t54), ((uint8_t)47ULL));
                            ((uint8_t *)&t54)[1] = 1;
                            uint8_t t55 = (gm_eqb44cb3cf1n(((uint8_t *)&t53), ((uint8_t *)&t54)));
                            if (!t55) {
                                goto gm_lb7;
                            }
                            int32_t t56 = gm_l3;
                            int32_t r57; bool o58 = __builtin_sub_overflow(t56, ((int32_t)1LL), &r57);
                            if (o58) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 215, 13);
                            int32_t t59 = r57;
                            gm_l3 = t59;
                            uint64_t t60 = gm_l2;
                            uint64_t r61; bool o62 = __builtin_add_overflow(t60, ((uint64_t)2ULL), &r61);
                            if (o62) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 216, 13);
                            uint64_t t63 = r61;
                            gm_l2 = t63;
                            goto gm_lb6;
                        }
gm_lb7:;
                        uint8_t t64 = gm_l4;
                        uint8_t t65 = ((t64 == ((uint8_t)10ULL)));
                        if (t65) {
                            void * t66 = gm_l0;
                            void * t67 = (void *)(((uint8_t *)t66) + 184);
                            uint64_t t68 = gm_l2;
                            if (!((uint64_t)(t68) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 218, 34);
                            uint32_t t69 = (uint32_t)t68;
                            gm_b0_1 t70 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t67, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t t71 = gm_l2;
                            uint64_t r72; bool o73 = __builtin_add_overflow(t71, ((uint64_t)1ULL), &r72);
                            if (o73) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 219, 13);
                            uint64_t t74 = r72;
                            gm_l2 = t74;
                        } else {
                            {
                                {
                                    uint8_t t75 = gm_l4;
                                    uint8_t t76 = ((t75 == ((uint8_t)13ULL)));
                                    if (!t76) {
                                        goto gm_lb9;
                                    }
                                    gm_tqs5p4n2tq19v t77 = gm_l5;
                                    gm_tqs5p4n2tq19v t78;
                                    GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)10ULL));
                                    ((uint8_t *)&t78)[1] = 1;
                                    uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
                                    if (!t79) {
                                        goto gm_lb9;
                                    }
                                    void * t80 = gm_l0;
                                    void * t81 = (void *)(((uint8_t *)t80) + 184);
                                    uint64_t t82 = gm_l2;
                                    if (!((uint64_t)(t82) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 221, 34);
                                    uint32_t t83 = (uint32_t)t82;
                                    gm_b0_1 t84 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t81, t83);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t85 = gm_l2;
                                    uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)2ULL), &r86);
                                    if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 222, 13);
                                    uint64_t t88 = r86;
                                    gm_l2 = t88;
                                    goto gm_lb8;
                                }
gm_lb9:;
                                uint8_t t89 = gm_l4;
                                uint8_t t90 = ((t89 == ((uint8_t)13ULL)));
                                if (t90) {
                                    void * t91 = gm_l0;
                                    uint64_t t92 = gm_l2;
                                    uint64_t t93 = gm_l2;
                                    uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                                    if (o95) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 224, 25);
                                    uint64_t t96 = r94;
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                                    gm_b0_1 t98 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t91, t92, t96, t97);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t99 = gm_l2;
                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
                                    if (o101) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 225, 13);
                                    uint64_t t102 = r100;
                                    gm_l2 = t102;
                                } else {
                                    uint64_t t103 = gm_l2;
                                    uint64_t r104; bool o105 = __builtin_add_overflow(t103, ((uint64_t)1ULL), &r104);
                                    if (o105) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 227, 13);
                                    uint64_t t106 = r104;
                                    gm_l2 = t106;
                                }
                            }
gm_lb8:;
                        }
                    }
gm_lb6:;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t107 = gm_l0;
    uint64_t t108 = gm_l2;
    GM_ST(uint64_t, (((uint8_t *)t107) + 24), t108);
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
extern __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_byte_b4v8vul(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_c_equality_u566nc4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* eq */
    gm_b16_8 gm_l4; /* op */
    gm_b16_8 gm_l5; /* written */
    gm_t3fcbuehh3bs2 gm_l6; /* kind */
    gm_b16_8 gm_l7; /* before */
    gm_b16_8 gm_l8; /* after */
    uint8_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 983u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l11;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)2ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 298, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    uint8_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint8_t)61ULL)));
    gm_l3 = t15;
    uint8_t t16 = gm_l3;
    if (t16) {
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sgpdmvc9s0d2p));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(2));
        gm_l4 = t17;
    } else {
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1c4sfff8ac39));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(6));
        gm_l4 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sphr6fu31dtrl));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(2));
        gm_l5 = t20;
    } else {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_stnlf4pvbut1c));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(2));
        gm_l5 = t21;
    }
    uint8_t t22 = gm_l3;
    if (t22) {
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)16ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t23);
    } else {
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)68ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t24);
    }
    {
        {
            uint64_t t25 = gm_l2;
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (!t26) {
                goto gm_lb2;
            }
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
            uint64_t t30 = gm_l2;
            uint64_t x33 = t30;
            uint64_t r31 = (uint64_t)(x33 - ((uint64_t)1ULL)); bool o32 = r31 > x33;
            if (o32) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 304, 55);
            uint64_t t34 = r31;
            if ((uintptr_t)t34 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t34, t29, gm_srcvmmksi0829pa, 304, 48);
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)t34 * 1));
            uint8_t t36 = gm_f_is_ascii_space_t2ltvst(t35);
            uint8_t t37 = (uint8_t)!t36;
            if (!t37) {
                goto gm_lb2;
            }
            gm_b16_8 t38;
            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s3p0rbs9hc3lg));
            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(1));
            gm_l7 = t38;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(0));
        gm_l7 = t39;
    }
gm_lb1:;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(0));
    gm_l8 = t40;
    {
        {
            void * t41 = gm_l0;
            gm_tqs5p4n2tq19v t42 = gm_f_peek_72bostn(t41);
            gm_l11 = t42;
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t43) {
                goto gm_lb4;
            }
            uint8_t t44 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l9 = t44;
            uint8_t t45 = gm_l9;
            uint8_t t46 = gm_f_is_ascii_space_t2ltvst(t45);
            uint8_t t47 = (uint8_t)!t46;
            if (t47) {
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s3p0rbs9hc3lg));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(1));
                gm_l8 = t48;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t49 = gm_l0;
        uint64_t t50 = gm_l2;
        void * t51 = gm_l0;
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
        gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t49, t50, t52));
        gm_b16_8 t54 = gm_l5;
        gm_b16_8 t55 = gm_l4;
        gm_t6j6smj7qoctu t56;
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t54);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
        gm_b16_8 t57 = gm_f_format_g637ghi((void *)NULL, cx, NULL, &t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_t4gut2c9fj1kt t59;
        gm_f_error_s6hn871((void *)&t59, (void *)NULL, cx, NULL, t53, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t59;
    }
    {
        void * t60 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t61 = gm_l4;
        gm_tnpifv20irnph t62;
        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t61);
        gm_b16_8 t63 = gm_f_format_ooibcq2((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
        void * t65 = gm_l0;
        uint64_t t66 = gm_l2;
        void * t67 = gm_l0;
        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
        gm_tl874t2atnlh3 t69 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t65, t66, t68));
        gm_b16_8 t70 = gm_l7;
        gm_b16_8 t71 = gm_l4;
        gm_b16_8 t72 = gm_l8;
        gm_tfeab279c16rr t73;
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 32), t72);
        gm_b16_8 t74 = gm_f_format_dsta2ql((void *)NULL, cx, NULL, &t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
        gm_b0_1 t76 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t60, t64, t69, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 32));
        gm_b0_1 t79 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t78, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t80 = gm_l0;
        uint64_t t81 = gm_l2;
        void * t82 = gm_l0;
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 24));
        gm_b0_1 t84 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t80, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l6)), t81, t83);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_c_equality_u566nc4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* eq */
    gm_b16_8 gm_l4; /* op */
    gm_b16_8 gm_l5; /* written */
    gm_t3fcbuehh3bs2 gm_l6; /* kind */
    gm_b16_8 gm_l7; /* before */
    gm_b16_8 gm_l8; /* after */
    uint8_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 983u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l11;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)2ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 298, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    uint8_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint8_t)61ULL)));
    gm_l3 = t15;
    uint8_t t16 = gm_l3;
    if (t16) {
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sgpdmvc9s0d2p));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(2));
        gm_l4 = t17;
    } else {
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1c4sfff8ac39));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(6));
        gm_l4 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sphr6fu31dtrl));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(2));
        gm_l5 = t20;
    } else {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_stnlf4pvbut1c));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(2));
        gm_l5 = t21;
    }
    uint8_t t22 = gm_l3;
    if (t22) {
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)16ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t23);
    } else {
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)68ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t24);
    }
    {
        {
            uint64_t t25 = gm_l2;
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (!t26) {
                goto gm_lb2;
            }
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
            uint64_t t30 = gm_l2;
            uint64_t x33 = t30;
            uint64_t r31 = (uint64_t)(x33 - ((uint64_t)1ULL)); bool o32 = r31 > x33;
            if (o32) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 304, 55);
            uint64_t t34 = r31;
            if ((uintptr_t)t34 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t34, t29, gm_srcvmmksi0829pa, 304, 48);
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)t34 * 1));
            uint8_t t36 = gm_f_is_ascii_space_t2ltvst(t35);
            uint8_t t37 = (uint8_t)!t36;
            if (!t37) {
                goto gm_lb2;
            }
            gm_b16_8 t38;
            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s3p0rbs9hc3lg));
            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(1));
            gm_l7 = t38;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(0));
        gm_l7 = t39;
    }
gm_lb1:;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(0));
    gm_l8 = t40;
    {
        {
            void * t41 = gm_l0;
            gm_tqs5p4n2tq19v t42 = gm_f_peek_72bostn(t41);
            gm_l11 = t42;
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t43) {
                goto gm_lb4;
            }
            uint8_t t44 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l9 = t44;
            uint8_t t45 = gm_l9;
            uint8_t t46 = gm_f_is_ascii_space_t2ltvst(t45);
            uint8_t t47 = (uint8_t)!t46;
            if (t47) {
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s3p0rbs9hc3lg));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(1));
                gm_l8 = t48;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t49 = gm_l0;
        uint64_t t50 = gm_l2;
        void * t51 = gm_l0;
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
        gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t49, t50, t52));
        gm_b16_8 t54 = gm_l5;
        gm_b16_8 t55 = gm_l4;
        gm_t6j6smj7qoctu t56;
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t54);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
        gm_b16_8 t57 = gm_f_format_g637ghi_s3ehn79((void *)NULL, cx, NULL, &t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_t4gut2c9fj1kt t59;
        gm_f_error_s6hn871_s3ehn79((void *)&t59, (void *)NULL, cx, NULL, t53, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t59;
    }
    {
        void * t60 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t61 = gm_l4;
        gm_tnpifv20irnph t62;
        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t61);
        gm_b16_8 t63 = gm_f_format_ooibcq2_s3ehn79((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
        void * t65 = gm_l0;
        uint64_t t66 = gm_l2;
        void * t67 = gm_l0;
        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
        gm_tl874t2atnlh3 t69 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t65, t66, t68));
        gm_b16_8 t70 = gm_l7;
        gm_b16_8 t71 = gm_l4;
        gm_b16_8 t72 = gm_l8;
        gm_tfeab279c16rr t73;
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 32), t72);
        gm_b16_8 t74 = gm_f_format_dsta2ql_s3ehn79((void *)NULL, cx, NULL, &t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
        gm_b0_1 t76 = gm_f_add_fix_0gkcr4c_s3ehn79((void *)NULL, cx, NULL, t60, t64, t69, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 32));
        gm_b0_1 t79 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t78, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t80 = gm_l0;
        uint64_t t81 = gm_l2;
        void * t82 = gm_l0;
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 24));
        gm_b0_1 t84 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t80, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l6)), t81, t83);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_c_equality_u566nc4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* eq */
    gm_b16_8 gm_l4; /* op */
    gm_b16_8 gm_l5; /* written */
    gm_t3fcbuehh3bs2 gm_l6; /* kind */
    gm_b16_8 gm_l7; /* before */
    gm_b16_8 gm_l8; /* after */
    uint8_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 983u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l11;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)2ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 298, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    uint8_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint8_t)61ULL)));
    gm_l3 = t15;
    uint8_t t16 = gm_l3;
    if (t16) {
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sgpdmvc9s0d2p));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(2));
        gm_l4 = t17;
    } else {
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1c4sfff8ac39));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(6));
        gm_l4 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sphr6fu31dtrl));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(2));
        gm_l5 = t20;
    } else {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_stnlf4pvbut1c));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(2));
        gm_l5 = t21;
    }
    uint8_t t22 = gm_l3;
    if (t22) {
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)16ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t23);
    } else {
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)68ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t24);
    }
    {
        {
            uint64_t t25 = gm_l2;
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (!t26) {
                goto gm_lb2;
            }
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
            uint64_t t30 = gm_l2;
            uint64_t x33 = t30;
            uint64_t r31 = (uint64_t)(x33 - ((uint64_t)1ULL)); bool o32 = r31 > x33;
            if (o32) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 304, 55);
            uint64_t t34 = r31;
            if ((uintptr_t)t34 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t34, t29, gm_srcvmmksi0829pa, 304, 48);
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)t34 * 1));
            uint8_t t36 = gm_f_is_ascii_space_t2ltvst(t35);
            uint8_t t37 = (uint8_t)!t36;
            if (!t37) {
                goto gm_lb2;
            }
            gm_b16_8 t38;
            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s3p0rbs9hc3lg));
            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(1));
            gm_l7 = t38;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(0));
        gm_l7 = t39;
    }
gm_lb1:;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(0));
    gm_l8 = t40;
    {
        {
            void * t41 = gm_l0;
            gm_tqs5p4n2tq19v t42 = gm_f_peek_72bostn(t41);
            gm_l11 = t42;
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t43) {
                goto gm_lb4;
            }
            uint8_t t44 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l9 = t44;
            uint8_t t45 = gm_l9;
            uint8_t t46 = gm_f_is_ascii_space_t2ltvst(t45);
            uint8_t t47 = (uint8_t)!t46;
            if (t47) {
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s3p0rbs9hc3lg));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(1));
                gm_l8 = t48;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t49 = gm_l0;
        uint64_t t50 = gm_l2;
        void * t51 = gm_l0;
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
        gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t49, t50, t52));
        gm_b16_8 t54 = gm_l5;
        gm_b16_8 t55 = gm_l4;
        gm_t6j6smj7qoctu t56;
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t54);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
        gm_b16_8 t57 = gm_f_format_g637ghi_s8bq5vr((void *)NULL, cx, NULL, &t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_t4gut2c9fj1kt t59;
        gm_f_error_s6hn871_s8bq5vr((void *)&t59, (void *)NULL, cx, NULL, t53, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t59;
    }
    {
        void * t60 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t61 = gm_l4;
        gm_tnpifv20irnph t62;
        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t61);
        gm_b16_8 t63 = gm_f_format_ooibcq2_s8bq5vr((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
        void * t65 = gm_l0;
        uint64_t t66 = gm_l2;
        void * t67 = gm_l0;
        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
        gm_tl874t2atnlh3 t69 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t65, t66, t68));
        gm_b16_8 t70 = gm_l7;
        gm_b16_8 t71 = gm_l4;
        gm_b16_8 t72 = gm_l8;
        gm_tfeab279c16rr t73;
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 32), t72);
        gm_b16_8 t74 = gm_f_format_dsta2ql_s8bq5vr((void *)NULL, cx, NULL, &t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
        gm_b0_1 t76 = gm_f_add_fix_0gkcr4c_s8bq5vr((void *)NULL, cx, NULL, t60, t64, t69, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 32));
        gm_b0_1 t79 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t78, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t80 = gm_l0;
        uint64_t t81 = gm_l2;
        void * t82 = gm_l0;
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 24));
        gm_b0_1 t84 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t80, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l6)), t81, t83);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_c_equality_u566nc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_c_equality_u566nc4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* eq */
    gm_b16_8 gm_l4; /* op */
    gm_b16_8 gm_l5; /* written */
    gm_t3fcbuehh3bs2 gm_l6; /* kind */
    gm_b16_8 gm_l7; /* before */
    gm_b16_8 gm_l8; /* after */
    uint8_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 983u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l11;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)2ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 298, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    uint8_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint8_t)61ULL)));
    gm_l3 = t15;
    uint8_t t16 = gm_l3;
    if (t16) {
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sgpdmvc9s0d2p));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(2));
        gm_l4 = t17;
    } else {
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_s1c4sfff8ac39));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(6));
        gm_l4 = t18;
    }
    uint8_t t19 = gm_l3;
    if (t19) {
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sphr6fu31dtrl));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(2));
        gm_l5 = t20;
    } else {
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_stnlf4pvbut1c));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(2));
        gm_l5 = t21;
    }
    uint8_t t22 = gm_l3;
    if (t22) {
        gm_t9qkh0rsooc8d t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)16ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t23);
    } else {
        gm_t9qkh0rsooc8d t24;
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)68ULL));
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&gm_l6 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&gm_l6 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l6 + 8), t24);
    }
    {
        {
            uint64_t t25 = gm_l2;
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (!t26) {
                goto gm_lb2;
            }
            void * t27 = gm_l0;
            void * t28 = GM_LD(void *, (((uint8_t *)t27) + 8));
            uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 8) + 8));
            uint64_t t30 = gm_l2;
            uint64_t x33 = t30;
            uint64_t r31 = (uint64_t)(x33 - ((uint64_t)1ULL)); bool o32 = r31 > x33;
            if (o32) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 304, 55);
            uint64_t t34 = r31;
            if ((uintptr_t)t34 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t34, t29, gm_srcvmmksi0829pa, 304, 48);
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)t34 * 1));
            uint8_t t36 = gm_f_is_ascii_space_t2ltvst(t35);
            uint8_t t37 = (uint8_t)!t36;
            if (!t37) {
                goto gm_lb2;
            }
            gm_b16_8 t38;
            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s3p0rbs9hc3lg));
            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(1));
            gm_l7 = t38;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(0));
        gm_l7 = t39;
    }
gm_lb1:;
    gm_b16_8 t40;
    GM_ST(void *, (uint8_t *)&t40, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t40 + 8, (uintptr_t)(0));
    gm_l8 = t40;
    {
        {
            void * t41 = gm_l0;
            gm_tqs5p4n2tq19v t42 = gm_f_peek_72bostn(t41);
            gm_l11 = t42;
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t43) {
                goto gm_lb4;
            }
            uint8_t t44 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l9 = t44;
            uint8_t t45 = gm_l9;
            uint8_t t46 = gm_f_is_ascii_space_t2ltvst(t45);
            uint8_t t47 = (uint8_t)!t46;
            if (t47) {
                gm_b16_8 t48;
                GM_ST(void *, (uint8_t *)&t48, (void *)(gm_s3p0rbs9hc3lg));
                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(1));
                gm_l8 = t48;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        void * t49 = gm_l0;
        uint64_t t50 = gm_l2;
        void * t51 = gm_l0;
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
        gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t49, t50, t52));
        gm_b16_8 t54 = gm_l5;
        gm_b16_8 t55 = gm_l4;
        gm_t6j6smj7qoctu t56;
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t54);
        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
        gm_b16_8 t57 = gm_f_format_g637ghi_sso7d0d((void *)NULL, cx, NULL, &t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
        gm_t4gut2c9fj1kt t59;
        gm_f_error_s6hn871_sso7d0d((void *)&t59, (void *)NULL, cx, NULL, t53, t58);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t59;
    }
    {
        void * t60 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t61 = gm_l4;
        gm_tnpifv20irnph t62;
        GM_ST(gm_b16_8, ((uint8_t *)&t62 + 0), t61);
        gm_b16_8 t63 = gm_f_format_ooibcq2_sso7d0d((void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
        void * t65 = gm_l0;
        uint64_t t66 = gm_l2;
        void * t67 = gm_l0;
        uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
        gm_tl874t2atnlh3 t69 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t65, t66, t68));
        gm_b16_8 t70 = gm_l7;
        gm_b16_8 t71 = gm_l4;
        gm_b16_8 t72 = gm_l8;
        gm_tfeab279c16rr t73;
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 0), t70);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 16), t71);
        GM_ST(gm_b16_8, ((uint8_t *)&t73 + 32), t72);
        gm_b16_8 t74 = gm_f_format_dsta2ql_sso7d0d((void *)NULL, cx, NULL, &t73);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&t74));
        gm_b0_1 t76 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t60, t64, t69, t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t77 = gm_l0;
        void * t78 = GM_LD(void *, (((uint8_t *)t77) + 32));
        gm_b0_1 t79 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t78, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l10)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t80 = gm_l0;
        uint64_t t81 = gm_l2;
        void * t82 = gm_l0;
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)t82) + 24));
        gm_b0_1 t84 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t80, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l6)), t81, t83);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_close_all_brackets_bql4j88 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tl874t2atnlh3 gm_l2; /* here */
    gm_t2eb59dvglnle gm_l3; /* b */
    void * gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* open */
    GM_STACK_CHECK(&F, 703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu1ap1uj3psaf gm_l7;
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    uint64_t t7 = gm_l1;
    gm_tl874t2atnlh3 t8 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t5, t6, t7));
    gm_l2 = t8;
    {
        for (;;) {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 120);
            gm_f_pop_1q0s3gu((void *)&gm_l7, t10);
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            gm_t2eb59dvglnle t12 = GM_LD(gm_t2eb59dvglnle, ((uint8_t *)&gm_l7));
            gm_l3 = t12;
            {
                void * t13 = gm_l0;
                gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                uint8_t t15 = GM_LD(uint8_t, ((uint8_t *)&t14));
                uint64_t t16 = (uint64_t)t15;
                void * t17 = (void *)((((uint8_t *)t13) + 160) + (uintptr_t)t16 * 8);
                gm_l4 = t17;
                void * t18 = gm_l4;
                void * t19 = gm_l4;
                uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)t19));
                uint64_t x23 = t20;
                uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
                if (o22) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 575, 9);
                uint64_t t24 = r21;
                GM_ST(uint64_t, ((uint8_t *)t18), t24);
                gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                gm_t9qkh0rsooc8d t26 = gm_f_opener_8hqhoc3(t25);
                gm_b16_8 t27 = gm_f_punct_text_ov4r40u(t26);
                gm_l5 = t27;
                {
                    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
                    gm_b16_8 t29 = gm_l5;
                    gm_tnpifv20irnph t30;
                    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
                    gm_b16_8 t31 = gm_f_format_t32jdqr((void *)NULL, cx, NULL, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                    gm_t4gut2c9fj1kt t33;
                    gm_f_error_s6hn871((void *)&t33, (void *)NULL, cx, NULL, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l6 = t33;
                }
                void * t34 = (void *)((uint8_t *)&F.l6);
                gm_tl874t2atnlh3 t35 = gm_l2;
                gm_b16_8 t36 = gm_l5;
                gm_tnpifv20irnph t37;
                GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
                gm_b16_8 t38 = gm_f_format_d7osfot((void *)NULL, cx, NULL, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
                gm_b0_1 t40 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t34, t35, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t41 = gm_l0;
                    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 32));
                    gm_b0_1 t43 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t42, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t44 = gm_l0;
                    void * t45 = (void *)(((uint8_t *)t44) + 40);
                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                    gm_t9qkh0rsooc8d t47 = gm_f_closer_fus0off(t46);
                    gm_tl874t2atnlh3 t48 = gm_l2;
                    gm_t3fcbuehh3bs2 t49;
                    GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                    gm_tm4pc0emhrv1g t50;
                    GM_ST(uint32_t, (uint8_t *)&t50 + 44, 0);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t50 + 0), t49);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t50 + 32), t48);
                    gm_b0_1 t51 = gm_f_push_pnf14h1((void *)NULL, cx, NULL, t45, &t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_close_all_brackets_bql4j88 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tl874t2atnlh3 gm_l2; /* here */
    gm_t2eb59dvglnle gm_l3; /* b */
    void * gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* open */
    GM_STACK_CHECK(&F, 703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu1ap1uj3psaf gm_l7;
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    uint64_t t7 = gm_l1;
    gm_tl874t2atnlh3 t8 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t5, t6, t7));
    gm_l2 = t8;
    {
        for (;;) {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 120);
            gm_f_pop_1q0s3gu((void *)&gm_l7, t10);
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            gm_t2eb59dvglnle t12 = GM_LD(gm_t2eb59dvglnle, ((uint8_t *)&gm_l7));
            gm_l3 = t12;
            {
                void * t13 = gm_l0;
                gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                uint8_t t15 = GM_LD(uint8_t, ((uint8_t *)&t14));
                uint64_t t16 = (uint64_t)t15;
                void * t17 = (void *)((((uint8_t *)t13) + 160) + (uintptr_t)t16 * 8);
                gm_l4 = t17;
                void * t18 = gm_l4;
                void * t19 = gm_l4;
                uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)t19));
                uint64_t x23 = t20;
                uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
                if (o22) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 575, 9);
                uint64_t t24 = r21;
                GM_ST(uint64_t, ((uint8_t *)t18), t24);
                gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                gm_t9qkh0rsooc8d t26 = gm_f_opener_8hqhoc3(t25);
                gm_b16_8 t27 = gm_f_punct_text_ov4r40u(t26);
                gm_l5 = t27;
                {
                    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
                    gm_b16_8 t29 = gm_l5;
                    gm_tnpifv20irnph t30;
                    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
                    gm_b16_8 t31 = gm_f_format_t32jdqr_s3ehn79((void *)NULL, cx, NULL, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                    gm_t4gut2c9fj1kt t33;
                    gm_f_error_s6hn871_s3ehn79((void *)&t33, (void *)NULL, cx, NULL, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l6 = t33;
                }
                void * t34 = (void *)((uint8_t *)&F.l6);
                gm_tl874t2atnlh3 t35 = gm_l2;
                gm_b16_8 t36 = gm_l5;
                gm_tnpifv20irnph t37;
                GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
                gm_b16_8 t38 = gm_f_format_d7osfot_s3ehn79((void *)NULL, cx, NULL, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
                gm_b0_1 t40 = gm_f_add_label_50fj7vv_s3ehn79((void *)NULL, cx, NULL, t34, t35, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t41 = gm_l0;
                    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 32));
                    gm_b0_1 t43 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t42, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t44 = gm_l0;
                    void * t45 = (void *)(((uint8_t *)t44) + 40);
                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                    gm_t9qkh0rsooc8d t47 = gm_f_closer_fus0off(t46);
                    gm_tl874t2atnlh3 t48 = gm_l2;
                    gm_t3fcbuehh3bs2 t49;
                    GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                    gm_tm4pc0emhrv1g t50;
                    GM_ST(uint32_t, (uint8_t *)&t50 + 44, 0);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t50 + 0), t49);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t50 + 32), t48);
                    gm_b0_1 t51 = gm_f_push_pnf14h1_s3ehn79((void *)NULL, cx, NULL, t45, &t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_close_all_brackets_bql4j88 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tl874t2atnlh3 gm_l2; /* here */
    gm_t2eb59dvglnle gm_l3; /* b */
    void * gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* open */
    GM_STACK_CHECK(&F, 703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu1ap1uj3psaf gm_l7;
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    uint64_t t7 = gm_l1;
    gm_tl874t2atnlh3 t8 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t5, t6, t7));
    gm_l2 = t8;
    {
        for (;;) {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 120);
            gm_f_pop_1q0s3gu((void *)&gm_l7, t10);
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            gm_t2eb59dvglnle t12 = GM_LD(gm_t2eb59dvglnle, ((uint8_t *)&gm_l7));
            gm_l3 = t12;
            {
                void * t13 = gm_l0;
                gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                uint8_t t15 = GM_LD(uint8_t, ((uint8_t *)&t14));
                uint64_t t16 = (uint64_t)t15;
                void * t17 = (void *)((((uint8_t *)t13) + 160) + (uintptr_t)t16 * 8);
                gm_l4 = t17;
                void * t18 = gm_l4;
                void * t19 = gm_l4;
                uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)t19));
                uint64_t x23 = t20;
                uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
                if (o22) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 575, 9);
                uint64_t t24 = r21;
                GM_ST(uint64_t, ((uint8_t *)t18), t24);
                gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                gm_t9qkh0rsooc8d t26 = gm_f_opener_8hqhoc3(t25);
                gm_b16_8 t27 = gm_f_punct_text_ov4r40u(t26);
                gm_l5 = t27;
                {
                    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
                    gm_b16_8 t29 = gm_l5;
                    gm_tnpifv20irnph t30;
                    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
                    gm_b16_8 t31 = gm_f_format_t32jdqr_s8bq5vr((void *)NULL, cx, NULL, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                    gm_t4gut2c9fj1kt t33;
                    gm_f_error_s6hn871_s8bq5vr((void *)&t33, (void *)NULL, cx, NULL, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l6 = t33;
                }
                void * t34 = (void *)((uint8_t *)&F.l6);
                gm_tl874t2atnlh3 t35 = gm_l2;
                gm_b16_8 t36 = gm_l5;
                gm_tnpifv20irnph t37;
                GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
                gm_b16_8 t38 = gm_f_format_d7osfot_s8bq5vr((void *)NULL, cx, NULL, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
                gm_b0_1 t40 = gm_f_add_label_50fj7vv_s8bq5vr((void *)NULL, cx, NULL, t34, t35, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t41 = gm_l0;
                    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 32));
                    gm_b0_1 t43 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t42, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t44 = gm_l0;
                    void * t45 = (void *)(((uint8_t *)t44) + 40);
                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                    gm_t9qkh0rsooc8d t47 = gm_f_closer_fus0off(t46);
                    gm_tl874t2atnlh3 t48 = gm_l2;
                    gm_t3fcbuehh3bs2 t49;
                    GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                    gm_tm4pc0emhrv1g t50;
                    GM_ST(uint32_t, (uint8_t *)&t50 + 44, 0);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t50 + 0), t49);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t50 + 32), t48);
                    gm_b0_1 t51 = gm_f_push_pnf14h1_s8bq5vr((void *)NULL, cx, NULL, t45, &t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_close_all_brackets_bql4j88_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_close_all_brackets_bql4j88 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tl874t2atnlh3 gm_l2; /* here */
    gm_t2eb59dvglnle gm_l3; /* b */
    void * gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* open */
    GM_STACK_CHECK(&F, 703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tu1ap1uj3psaf gm_l7;
    void * t5 = gm_l0;
    uint64_t t6 = gm_l1;
    uint64_t t7 = gm_l1;
    gm_tl874t2atnlh3 t8 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t5, t6, t7));
    gm_l2 = t8;
    {
        for (;;) {
            void * t9 = gm_l0;
            void * t10 = (void *)(((uint8_t *)t9) + 120);
            gm_f_pop_1q0s3gu((void *)&gm_l7, t10);
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t11) {
                goto gm_lb1;
            }
            gm_t2eb59dvglnle t12 = GM_LD(gm_t2eb59dvglnle, ((uint8_t *)&gm_l7));
            gm_l3 = t12;
            {
                void * t13 = gm_l0;
                gm_t9qkh0rsooc8d t14 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                uint8_t t15 = GM_LD(uint8_t, ((uint8_t *)&t14));
                uint64_t t16 = (uint64_t)t15;
                void * t17 = (void *)((((uint8_t *)t13) + 160) + (uintptr_t)t16 * 8);
                gm_l4 = t17;
                void * t18 = gm_l4;
                void * t19 = gm_l4;
                uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)t19));
                uint64_t x23 = t20;
                uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
                if (o22) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 575, 9);
                uint64_t t24 = r21;
                GM_ST(uint64_t, ((uint8_t *)t18), t24);
                gm_t9qkh0rsooc8d t25 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                gm_t9qkh0rsooc8d t26 = gm_f_opener_8hqhoc3(t25);
                gm_b16_8 t27 = gm_f_punct_text_ov4r40u(t26);
                gm_l5 = t27;
                {
                    gm_tl874t2atnlh3 t28 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
                    gm_b16_8 t29 = gm_l5;
                    gm_tnpifv20irnph t30;
                    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
                    gm_b16_8 t31 = gm_f_format_t32jdqr_sso7d0d((void *)NULL, cx, NULL, t30);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
                    gm_t4gut2c9fj1kt t33;
                    gm_f_error_s6hn871_sso7d0d((void *)&t33, (void *)NULL, cx, NULL, t28, t32);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l6 = t33;
                }
                void * t34 = (void *)((uint8_t *)&F.l6);
                gm_tl874t2atnlh3 t35 = gm_l2;
                gm_b16_8 t36 = gm_l5;
                gm_tnpifv20irnph t37;
                GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
                gm_b16_8 t38 = gm_f_format_d7osfot_sso7d0d((void *)NULL, cx, NULL, t37);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
                gm_b0_1 t40 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t34, t35, t39);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t41 = gm_l0;
                    void * t42 = GM_LD(void *, (((uint8_t *)t41) + 32));
                    gm_b0_1 t43 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t42, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t44 = gm_l0;
                    void * t45 = (void *)(((uint8_t *)t44) + 40);
                    gm_t9qkh0rsooc8d t46 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l3));
                    gm_t9qkh0rsooc8d t47 = gm_f_closer_fus0off(t46);
                    gm_tl874t2atnlh3 t48 = gm_l2;
                    gm_t3fcbuehh3bs2 t49;
                    GM_ST(uint8_t, (uint8_t *)&t49 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t49 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t49 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t49 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t49 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t49 + 8), t47);
                    gm_tm4pc0emhrv1g t50;
                    GM_ST(uint32_t, (uint8_t *)&t50 + 44, 0);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t50 + 0), t49);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t50 + 32), t48);
                    gm_b0_1 t51 = gm_f_push_pnf14h1_sso7d0d((void *)NULL, cx, NULL, t45, &t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_close_bracket_tbjprpe F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* c */
    gm_tl874t2atnlh3 gm_l2; /* at */
    gm_b16_8 gm_l3; /* items */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    gm_t2eb59dvglnle gm_l8; /* skipped */
    void * gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* open */
    void * gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 867u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 120));
    gm_l3 = t11;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t x15 = t12;
    uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 593, 10);
    uint64_t t16 = r13;
    gm_l4 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t17 > ((uint64_t)0ULL));
            if (!t18) {
                goto gm_lb1;
            }
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t21 = gm_l4;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcvmmksi0829pa, 594, 28);
            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
            gm_t9qkh0rsooc8d t23 = gm_f_closer_fus0off(t22);
            gm_t9qkh0rsooc8d t24 = gm_l1;
            uint8_t t25 = (!gm_eqv3tj1pu43g(((uint8_t *)&t23), ((uint8_t *)&t24)));
            if (!t25) {
                goto gm_lb1;
            }
            {
                uint64_t t26 = gm_l4;
                uint64_t x29 = t26;
                uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
                if (o28) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 594, 54);
                uint64_t t30 = r27;
                gm_l4 = t30;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t31 = gm_l4;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 595, 14);
    uint64_t t34 = r32;
    gm_l6 = t34;
    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l5 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l6;
            uint64_t t37 = gm_l5;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t39 = gm_l6;
                        gm_l7 = t39;
                        void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t42 = gm_l7;
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l8 = t43;
                        void * t44 = gm_l0;
                        gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        uint8_t t46 = GM_LD(uint8_t, ((uint8_t *)&t45));
                        uint64_t t47 = (uint64_t)t46;
                        void * t48 = (void *)((((uint8_t *)t44) + 160) + (uintptr_t)t47 * 8);
                        gm_l9 = t48;
                        void * t49 = gm_l9;
                        void * t50 = gm_l9;
                        uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)t50));
                        uint64_t x54 = t51;
                        uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
                        if (o53) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 597, 9);
                        uint64_t t55 = r52;
                        GM_ST(uint64_t, ((uint8_t *)t49), t55);
                        gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        gm_t9qkh0rsooc8d t57 = gm_f_opener_8hqhoc3(t56);
                        gm_b16_8 t58 = gm_f_punct_text_ov4r40u(t57);
                        gm_l10 = t58;
                        {
                            gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
                            gm_b16_8 t60 = gm_l10;
                            gm_tnpifv20irnph t61;
                            GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                            gm_b16_8 t62 = gm_f_format_t32jdqr((void *)NULL, cx, NULL, t61);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                            gm_t4gut2c9fj1kt t64;
                            gm_f_error_s6hn871((void *)&t64, (void *)NULL, cx, NULL, t59, t63);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l11 = t64;
                        }
                        {
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_tl874t2atnlh3 t66 = gm_l2;
                            gm_t9qkh0rsooc8d t67 = gm_l1;
                            gm_b16_8 t68 = gm_f_punct_text_ov4r40u(t67);
                            gm_b16_8 t69 = gm_l10;
                            gm_t6j6smj7qoctu t70;
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t69);
                            gm_b16_8 t71 = gm_f_format_7a5f58b((void *)NULL, cx, NULL, &t70);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                            gm_b0_1 t73 = gm_f_add_label_50fj7vv((void *)NULL, cx, NULL, t65, t66, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 32));
                            gm_b0_1 t76 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t75, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 595, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t77 = gm_l6;
            uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t78;
        }
    }
gm_lb4:;
    void * t79 = gm_l0;
    gm_t9qkh0rsooc8d t80 = gm_l1;
    gm_t9qkh0rsooc8d t81 = gm_f_closed_kind_830dbi1(t80);
    uint8_t t82 = GM_LD(uint8_t, ((uint8_t *)&t81));
    uint64_t t83 = (uint64_t)t82;
    void * t84 = (void *)((((uint8_t *)t79) + 160) + (uintptr_t)t83 * 8);
    gm_l12 = t84;
    void * t85 = gm_l12;
    void * t86 = gm_l12;
    uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)t86));
    uint64_t x90 = t87;
    uint64_t r88 = (uint64_t)(x90 - ((uint64_t)1ULL)); bool o89 = r88 > x90;
    if (o89) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 603, 5);
    uint64_t t91 = r88;
    GM_ST(uint64_t, ((uint8_t *)t85), t91);
    void * t92 = gm_l0;
    void * t93 = (void *)(((uint8_t *)t92) + 120);
    uint64_t t94 = gm_l4;
    gm_f_truncate_h4ov51t(t93, t94);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_close_bracket_tbjprpe F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* c */
    gm_tl874t2atnlh3 gm_l2; /* at */
    gm_b16_8 gm_l3; /* items */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    gm_t2eb59dvglnle gm_l8; /* skipped */
    void * gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* open */
    void * gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 867u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 120));
    gm_l3 = t11;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t x15 = t12;
    uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 593, 10);
    uint64_t t16 = r13;
    gm_l4 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t17 > ((uint64_t)0ULL));
            if (!t18) {
                goto gm_lb1;
            }
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t21 = gm_l4;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcvmmksi0829pa, 594, 28);
            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
            gm_t9qkh0rsooc8d t23 = gm_f_closer_fus0off(t22);
            gm_t9qkh0rsooc8d t24 = gm_l1;
            uint8_t t25 = (!gm_eqv3tj1pu43g(((uint8_t *)&t23), ((uint8_t *)&t24)));
            if (!t25) {
                goto gm_lb1;
            }
            {
                uint64_t t26 = gm_l4;
                uint64_t x29 = t26;
                uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
                if (o28) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 594, 54);
                uint64_t t30 = r27;
                gm_l4 = t30;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t31 = gm_l4;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 595, 14);
    uint64_t t34 = r32;
    gm_l6 = t34;
    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l5 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l6;
            uint64_t t37 = gm_l5;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t39 = gm_l6;
                        gm_l7 = t39;
                        void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t42 = gm_l7;
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l8 = t43;
                        void * t44 = gm_l0;
                        gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        uint8_t t46 = GM_LD(uint8_t, ((uint8_t *)&t45));
                        uint64_t t47 = (uint64_t)t46;
                        void * t48 = (void *)((((uint8_t *)t44) + 160) + (uintptr_t)t47 * 8);
                        gm_l9 = t48;
                        void * t49 = gm_l9;
                        void * t50 = gm_l9;
                        uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)t50));
                        uint64_t x54 = t51;
                        uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
                        if (o53) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 597, 9);
                        uint64_t t55 = r52;
                        GM_ST(uint64_t, ((uint8_t *)t49), t55);
                        gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        gm_t9qkh0rsooc8d t57 = gm_f_opener_8hqhoc3(t56);
                        gm_b16_8 t58 = gm_f_punct_text_ov4r40u(t57);
                        gm_l10 = t58;
                        {
                            gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
                            gm_b16_8 t60 = gm_l10;
                            gm_tnpifv20irnph t61;
                            GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                            gm_b16_8 t62 = gm_f_format_t32jdqr_s3ehn79((void *)NULL, cx, NULL, t61);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                            gm_t4gut2c9fj1kt t64;
                            gm_f_error_s6hn871_s3ehn79((void *)&t64, (void *)NULL, cx, NULL, t59, t63);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l11 = t64;
                        }
                        {
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_tl874t2atnlh3 t66 = gm_l2;
                            gm_t9qkh0rsooc8d t67 = gm_l1;
                            gm_b16_8 t68 = gm_f_punct_text_ov4r40u(t67);
                            gm_b16_8 t69 = gm_l10;
                            gm_t6j6smj7qoctu t70;
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t69);
                            gm_b16_8 t71 = gm_f_format_7a5f58b_s3ehn79((void *)NULL, cx, NULL, &t70);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                            gm_b0_1 t73 = gm_f_add_label_50fj7vv_s3ehn79((void *)NULL, cx, NULL, t65, t66, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 32));
                            gm_b0_1 t76 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t75, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 595, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t77 = gm_l6;
            uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t78;
        }
    }
gm_lb4:;
    void * t79 = gm_l0;
    gm_t9qkh0rsooc8d t80 = gm_l1;
    gm_t9qkh0rsooc8d t81 = gm_f_closed_kind_830dbi1(t80);
    uint8_t t82 = GM_LD(uint8_t, ((uint8_t *)&t81));
    uint64_t t83 = (uint64_t)t82;
    void * t84 = (void *)((((uint8_t *)t79) + 160) + (uintptr_t)t83 * 8);
    gm_l12 = t84;
    void * t85 = gm_l12;
    void * t86 = gm_l12;
    uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)t86));
    uint64_t x90 = t87;
    uint64_t r88 = (uint64_t)(x90 - ((uint64_t)1ULL)); bool o89 = r88 > x90;
    if (o89) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 603, 5);
    uint64_t t91 = r88;
    GM_ST(uint64_t, ((uint8_t *)t85), t91);
    void * t92 = gm_l0;
    void * t93 = (void *)(((uint8_t *)t92) + 120);
    uint64_t t94 = gm_l4;
    gm_f_truncate_h4ov51t(t93, t94);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_close_bracket_tbjprpe F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* c */
    gm_tl874t2atnlh3 gm_l2; /* at */
    gm_b16_8 gm_l3; /* items */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    gm_t2eb59dvglnle gm_l8; /* skipped */
    void * gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* open */
    void * gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 867u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 120));
    gm_l3 = t11;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t x15 = t12;
    uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 593, 10);
    uint64_t t16 = r13;
    gm_l4 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t17 > ((uint64_t)0ULL));
            if (!t18) {
                goto gm_lb1;
            }
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t21 = gm_l4;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcvmmksi0829pa, 594, 28);
            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
            gm_t9qkh0rsooc8d t23 = gm_f_closer_fus0off(t22);
            gm_t9qkh0rsooc8d t24 = gm_l1;
            uint8_t t25 = (!gm_eqv3tj1pu43g(((uint8_t *)&t23), ((uint8_t *)&t24)));
            if (!t25) {
                goto gm_lb1;
            }
            {
                uint64_t t26 = gm_l4;
                uint64_t x29 = t26;
                uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
                if (o28) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 594, 54);
                uint64_t t30 = r27;
                gm_l4 = t30;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t31 = gm_l4;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 595, 14);
    uint64_t t34 = r32;
    gm_l6 = t34;
    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l5 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l6;
            uint64_t t37 = gm_l5;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t39 = gm_l6;
                        gm_l7 = t39;
                        void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t42 = gm_l7;
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l8 = t43;
                        void * t44 = gm_l0;
                        gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        uint8_t t46 = GM_LD(uint8_t, ((uint8_t *)&t45));
                        uint64_t t47 = (uint64_t)t46;
                        void * t48 = (void *)((((uint8_t *)t44) + 160) + (uintptr_t)t47 * 8);
                        gm_l9 = t48;
                        void * t49 = gm_l9;
                        void * t50 = gm_l9;
                        uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)t50));
                        uint64_t x54 = t51;
                        uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
                        if (o53) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 597, 9);
                        uint64_t t55 = r52;
                        GM_ST(uint64_t, ((uint8_t *)t49), t55);
                        gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        gm_t9qkh0rsooc8d t57 = gm_f_opener_8hqhoc3(t56);
                        gm_b16_8 t58 = gm_f_punct_text_ov4r40u(t57);
                        gm_l10 = t58;
                        {
                            gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
                            gm_b16_8 t60 = gm_l10;
                            gm_tnpifv20irnph t61;
                            GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                            gm_b16_8 t62 = gm_f_format_t32jdqr_s8bq5vr((void *)NULL, cx, NULL, t61);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                            gm_t4gut2c9fj1kt t64;
                            gm_f_error_s6hn871_s8bq5vr((void *)&t64, (void *)NULL, cx, NULL, t59, t63);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l11 = t64;
                        }
                        {
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_tl874t2atnlh3 t66 = gm_l2;
                            gm_t9qkh0rsooc8d t67 = gm_l1;
                            gm_b16_8 t68 = gm_f_punct_text_ov4r40u(t67);
                            gm_b16_8 t69 = gm_l10;
                            gm_t6j6smj7qoctu t70;
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t69);
                            gm_b16_8 t71 = gm_f_format_7a5f58b_s8bq5vr((void *)NULL, cx, NULL, &t70);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                            gm_b0_1 t73 = gm_f_add_label_50fj7vv_s8bq5vr((void *)NULL, cx, NULL, t65, t66, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 32));
                            gm_b0_1 t76 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t75, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 595, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t77 = gm_l6;
            uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t78;
        }
    }
gm_lb4:;
    void * t79 = gm_l0;
    gm_t9qkh0rsooc8d t80 = gm_l1;
    gm_t9qkh0rsooc8d t81 = gm_f_closed_kind_830dbi1(t80);
    uint8_t t82 = GM_LD(uint8_t, ((uint8_t *)&t81));
    uint64_t t83 = (uint64_t)t82;
    void * t84 = (void *)((((uint8_t *)t79) + 160) + (uintptr_t)t83 * 8);
    gm_l12 = t84;
    void * t85 = gm_l12;
    void * t86 = gm_l12;
    uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)t86));
    uint64_t x90 = t87;
    uint64_t r88 = (uint64_t)(x90 - ((uint64_t)1ULL)); bool o89 = r88 > x90;
    if (o89) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 603, 5);
    uint64_t t91 = r88;
    GM_ST(uint64_t, ((uint8_t *)t85), t91);
    void * t92 = gm_l0;
    void * t93 = (void *)(((uint8_t *)t92) + 120);
    uint64_t t94 = gm_l4;
    gm_f_truncate_h4ov51t(t93, t94);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_close_bracket_tbjprpe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_close_bracket_tbjprpe F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* c */
    gm_tl874t2atnlh3 gm_l2; /* at */
    gm_b16_8 gm_l3; /* items */
    uint64_t gm_l4; /* i */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* k */
    gm_t2eb59dvglnle gm_l8; /* skipped */
    void * gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* open */
    void * gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 867u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 120));
    gm_l3 = t11;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t x15 = t12;
    uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 593, 10);
    uint64_t t16 = r13;
    gm_l4 = t16;
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint8_t t18 = (t17 > ((uint64_t)0ULL));
            if (!t18) {
                goto gm_lb1;
            }
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l3));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint64_t t21 = gm_l4;
            if ((uintptr_t)t21 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t21, t20, gm_srcvmmksi0829pa, 594, 28);
            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t19) + (uintptr_t)t21 * 16));
            gm_t9qkh0rsooc8d t23 = gm_f_closer_fus0off(t22);
            gm_t9qkh0rsooc8d t24 = gm_l1;
            uint8_t t25 = (!gm_eqv3tj1pu43g(((uint8_t *)&t23), ((uint8_t *)&t24)));
            if (!t25) {
                goto gm_lb1;
            }
            {
                uint64_t t26 = gm_l4;
                uint64_t x29 = t26;
                uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
                if (o28) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 594, 54);
                uint64_t t30 = r27;
                gm_l4 = t30;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t31 = gm_l4;
    uint64_t r32; bool o33 = __builtin_add_overflow(t31, ((uint64_t)1ULL), &r32);
    if (o33) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 595, 14);
    uint64_t t34 = r32;
    gm_l6 = t34;
    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    gm_l5 = t35;
    {
        for (;;) {
            uint64_t t36 = gm_l6;
            uint64_t t37 = gm_l5;
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb4;
            }
            {
                {
                    {
                        uint64_t t39 = gm_l6;
                        gm_l7 = t39;
                        void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t42 = gm_l7;
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l8 = t43;
                        void * t44 = gm_l0;
                        gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        uint8_t t46 = GM_LD(uint8_t, ((uint8_t *)&t45));
                        uint64_t t47 = (uint64_t)t46;
                        void * t48 = (void *)((((uint8_t *)t44) + 160) + (uintptr_t)t47 * 8);
                        gm_l9 = t48;
                        void * t49 = gm_l9;
                        void * t50 = gm_l9;
                        uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)t50));
                        uint64_t x54 = t51;
                        uint64_t r52 = (uint64_t)(x54 - ((uint64_t)1ULL)); bool o53 = r52 > x54;
                        if (o53) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 597, 9);
                        uint64_t t55 = r52;
                        GM_ST(uint64_t, ((uint8_t *)t49), t55);
                        gm_t9qkh0rsooc8d t56 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l8));
                        gm_t9qkh0rsooc8d t57 = gm_f_opener_8hqhoc3(t56);
                        gm_b16_8 t58 = gm_f_punct_text_ov4r40u(t57);
                        gm_l10 = t58;
                        {
                            gm_tl874t2atnlh3 t59 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l8) + 4));
                            gm_b16_8 t60 = gm_l10;
                            gm_tnpifv20irnph t61;
                            GM_ST(gm_b16_8, ((uint8_t *)&t61 + 0), t60);
                            gm_b16_8 t62 = gm_f_format_t32jdqr_sso7d0d((void *)NULL, cx, NULL, t61);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
                            gm_t4gut2c9fj1kt t64;
                            gm_f_error_s6hn871_sso7d0d((void *)&t64, (void *)NULL, cx, NULL, t59, t63);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l11 = t64;
                        }
                        {
                            void * t65 = (void *)((uint8_t *)&F.l11);
                            gm_tl874t2atnlh3 t66 = gm_l2;
                            gm_t9qkh0rsooc8d t67 = gm_l1;
                            gm_b16_8 t68 = gm_f_punct_text_ov4r40u(t67);
                            gm_b16_8 t69 = gm_l10;
                            gm_t6j6smj7qoctu t70;
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t69);
                            gm_b16_8 t71 = gm_f_format_7a5f58b_sso7d0d((void *)NULL, cx, NULL, &t70);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                            gm_b0_1 t73 = gm_f_add_label_50fj7vv_sso7d0d((void *)NULL, cx, NULL, t65, t66, t72);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t74 = gm_l0;
                            void * t75 = GM_LD(void *, (((uint8_t *)t74) + 32));
                            gm_b0_1 t76 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t75, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 595, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t77 = gm_l6;
            uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t78;
        }
    }
gm_lb4:;
    void * t79 = gm_l0;
    gm_t9qkh0rsooc8d t80 = gm_l1;
    gm_t9qkh0rsooc8d t81 = gm_f_closed_kind_830dbi1(t80);
    uint8_t t82 = GM_LD(uint8_t, ((uint8_t *)&t81));
    uint64_t t83 = (uint64_t)t82;
    void * t84 = (void *)((((uint8_t *)t79) + 160) + (uintptr_t)t83 * 8);
    gm_l12 = t84;
    void * t85 = gm_l12;
    void * t86 = gm_l12;
    uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)t86));
    uint64_t x90 = t87;
    uint64_t r88 = (uint64_t)(x90 - ((uint64_t)1ULL)); bool o89 = r88 > x90;
    if (o89) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 603, 5);
    uint64_t t91 = r88;
    GM_ST(uint64_t, ((uint8_t *)t85), t91);
    void * t92 = gm_l0;
    void * t93 = (void *)(((uint8_t *)t92) + 120);
    uint64_t t94 = gm_l4;
    gm_f_truncate_h4ov51t(t93, t94);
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
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_closed_kind_830dbi1(gm_t9qkh0rsooc8d a0);
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_closer_fus0off(gm_t9qkh0rsooc8d a0);
inline __attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_closing_na3a1ur(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_closing_na3a1ur F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    gm_t9qkh0rsooc8d gm_l1; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_taari1s0m51a7 gm_l2;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)8ULL));
            if (!t6) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a0) + 8));
            gm_l1 = t7;
            gm_t9qkh0rsooc8d t8 = gm_l1;
            gm_t9qkh0rsooc8d t9;
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)63ULL));
            gm_t9qkh0rsooc8d t10;
            GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)65ULL));
            gm_t9qkh0rsooc8d t11;
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)67ULL));
            gm_tk22flr9mh3ql t12;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 0), t9);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 1), t10);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 2), t11);
            uint8_t t13 = 0;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t12) + 0, ((uint8_t *)&t8))) t13 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t12) + 1, ((uint8_t *)&t8))) t13 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t12) + 2, ((uint8_t *)&t8))) t13 = 1;
            uint8_t t14 = (uint8_t)(t13);
            if (!t14) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t15 = gm_l1;
            gm_taari1s0m51a7 t16;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[1] = 1;
            gm_l2 = t16;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_taari1s0m51a7 t17;
            memset(&t17, 0, sizeof t17);
            gm_l2 = t17;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 57, 42);
    }
gm_lb1:;
    gm_taari1s0m51a7 t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_closing_na3a1ur_c(gm_t3fcbuehh3bs2 a0) { return gm_f_closing_na3a1ur(&a0); }
extern __attribute__((aligned(4))) gm_cskjv6t053tkje gm_f_current_char_ctktsl2(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_declaration_starts_at_mp730g1(void * a0, uint64_t a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_declaration_starts_at_mp730g1 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_t3fcbuehh3bs2 gm_l2; /* kind */
    uint64_t gm_l3; /* i */
    gm_b16_8 gm_l4; /* word */
    gm_b16_8 gm_l5; /* after */
    gm_t9qkh0rsooc8d gm_l6; /* k */
    GM_STACK_CHECK(&F, 706u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        {
            uint64_t t15 = gm_l1;
            uint8_t t16 = (!(t15 == ((uint64_t)0ULL)));
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = gm_l0;
            void * t18 = GM_LD(void *, (((uint8_t *)t17) + 8));
            uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
            uint64_t t20 = gm_l1;
            uint64_t x23 = t20;
            uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
            if (o22) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 554, 31);
            uint64_t t24 = r21;
            if ((uintptr_t)t24 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t24, t19, gm_srcvmmksi0829pa, 554, 24);
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t24 * 1));
            uint8_t t26 = (!(t25 == ((uint8_t)10ULL)));
            if (!t26) {
                goto gm_lb2;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t27 = gm_l1;
    gm_l3 = t27;
    {
        for (;;) {
            uint64_t t28 = gm_l3;
            void * t29 = gm_l0;
            uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t29) + 8) + 8));
            uint8_t t31 = (t28 < t30);
            if (!t31) {
                goto gm_lb3;
            }
            void * t32 = gm_l0;
            void * t33 = GM_LD(void *, (((uint8_t *)t32) + 8));
            uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t32) + 8) + 8));
            uint64_t t35 = gm_l3;
            if ((uintptr_t)t35 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t35, t34, gm_srcvmmksi0829pa, 556, 51);
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
            uint8_t t37 = gm_f_is_ident_cont_317fpdb(t36);
            if (!t37) {
                goto gm_lb3;
            }
            {
                uint64_t t38 = gm_l3;
                uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                if (o40) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 556, 64);
                uint64_t t41 = r39;
                gm_l3 = t41;
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 8));
    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 8) + 8));
    uint64_t t45 = gm_l1;
    uint64_t t46 = gm_l3;
    uint64_t t47 = (uintptr_t)t45;
    uint64_t t48 = (uintptr_t)t46;
    if (t47 > t48 || t48 > (uintptr_t)t44) gm_trap_slice(t47, t48, t44, gm_srcvmmksi0829pa, 557, 13);
    uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)t45;
    gm_b16_8 t50;
    GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t43 + (uintptr_t)t45 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
    gm_l4 = t50;
    {
        for (;;) {
            uint64_t t51 = gm_l3;
            void * t52 = gm_l0;
            uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t52) + 8) + 8));
            uint8_t t54 = (t51 < t53);
            if (!t54) {
                goto gm_lb6;
            }
            void * t55 = gm_l0;
            void * t56 = GM_LD(void *, (((uint8_t *)t55) + 8));
            uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 8) + 8));
            uint64_t t58 = gm_l3;
            if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srcvmmksi0829pa, 558, 30);
            uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t58 * 1));
            gm_tqs5p4n2tq19v t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)32ULL));
            GM_ST(uint8_t, ((uint8_t *)&t60 + 1), ((uint8_t)9ULL));
            uint8_t t61 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t60) + 0, ((uint8_t *)&t59))) t61 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t60) + 1, ((uint8_t *)&t59))) t61 = 1;
            uint8_t t62 = (uint8_t)(t61);
            if (!t62) {
                goto gm_lb6;
            }
            {
                uint64_t t63 = gm_l3;
                uint64_t r64; bool o65 = __builtin_add_overflow(t63, ((uint64_t)1ULL), &r64);
                if (o65) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 558, 57);
                uint64_t t66 = r64;
                gm_l3 = t66;
            }
gm_lb8:;
        }
    }
gm_lb6:;
    void * t67 = gm_l0;
    void * t68 = GM_LD(void *, (((uint8_t *)t67) + 8));
    uint64_t t69 = GM_LD(uint64_t, ((((uint8_t *)t67) + 8) + 8));
    uint64_t t70 = gm_l3;
    uint64_t t71 = (uintptr_t)t70;
    uint64_t t72 = (uintptr_t)t69;
    if (t71 > t72 || t72 > (uintptr_t)t69) gm_trap_slice(t71, t72, t69, gm_srcvmmksi0829pa, 559, 14);
    uint64_t t73 = ((uintptr_t)t69) - (uintptr_t)t70;
    gm_b16_8 t74;
    GM_ST(void *, (uint8_t *)&t74, (void *)(((uint8_t *)t68 + (uintptr_t)t70 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(t73));
    gm_l5 = t74;
    {
        {
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)7ULL));
            if (!t76) {
                goto gm_lb10;
            }
            gm_l7 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb10:;
        {
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)2ULL));
            if (!t78) {
                goto gm_lb11;
            }
            gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)a2) + 8));
            gm_l6 = t79;
            gm_t9qkh0rsooc8d t80 = gm_l6;
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&t80) + 0));
            uint8_t t82 = (uint8_t)((t81 == ((uint8_t)21ULL)));
            gm_t9qkh0rsooc8d t83;
            GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)21ULL));
            gm_l7 = t82;
            goto gm_lb9;
        }
gm_lb11:;
        {
            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)0ULL));
            if (!t85) {
                goto gm_lb12;
            }
            gm_b16_8 t86 = gm_l5;
            gm_b16_8 t87;
            GM_ST(void *, (uint8_t *)&t87, (void *)(gm_ss67f0gmfen1m));
            GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(2));
            uint8_t t88 = gm_f_starts_with_6vvt01e(t86, t87);
            if (t88) {
                gm_l9 = ((uint8_t)1);
            } else {
                gm_b16_8 t89 = gm_l4;
                gm_b16_8 t90;
                GM_ST(void *, (uint8_t *)&t90, (void *)(gm_s9r64t1166q1f));
                GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(4));
                gm_b16_8 t91;
                GM_ST(void *, (uint8_t *)&t91, (void *)(gm_srfagufvviad7));
                GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(5));
                gm_t6j6smj7qoctu t92;
                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t90);
                GM_ST(gm_b16_8, ((uint8_t *)&t92 + 16), t91);
                uint8_t t93 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t92) + 0, ((uint8_t *)&t89))) t93 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t92) + 16, ((uint8_t *)&t89))) t93 = 1;
                uint8_t t94 = (uint8_t)(t93);
                if (t94) {
                    gm_b16_8 t95 = gm_l5;
                    gm_b16_8 t96;
                    GM_ST(void *, (uint8_t *)&t96, (void *)(gm_sb54ui2amic32));
                    GM_ST(uintptr_t, (uint8_t *)&t96 + 8, (uintptr_t)(1));
                    uint8_t t97 = gm_f_starts_with_6vvt01e(t95, t96);
                    gm_l10 = t97;
                } else {
                    gm_l10 = ((uint8_t)0);
                }
                uint8_t t98 = gm_l10;
                gm_l9 = t98;
            }
            uint8_t t99 = gm_l9;
            if (t99) {
                gm_l8 = ((uint8_t)1);
            } else {
                gm_b16_8 t100 = gm_l4;
                gm_b16_8 t101;
                GM_ST(void *, (uint8_t *)&t101, (void *)(gm_sic5vsema0r36));
                GM_ST(uintptr_t, (uint8_t *)&t101 + 8, (uintptr_t)(7));
                uint8_t t102 = (gm_eq0iqiubfm7e(((uint8_t *)&t100), ((uint8_t *)&t101)));
                if (t102) {
                    uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t104 = (t103 > ((uint64_t)0ULL));
                    gm_l12 = t104;
                } else {
                    gm_l12 = ((uint8_t)0);
                }
                uint8_t t105 = gm_l12;
                if (t105) {
                    void * t106 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t107)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t107, gm_srcvmmksi0829pa, 565, 62);
                    uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)t106) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t109 = ((t108 == ((uint8_t)40ULL)));
                    if (t109) {
                        gm_l13 = ((uint8_t)1);
                    } else {
                        void * t110 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t111, gm_srcvmmksi0829pa, 565, 103);
                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)t110) + (uintptr_t)((uint64_t)0ULL) * 1));
                        uint8_t t113 = gm_f_is_ident_start_rjefpfm(t112);
                        gm_l13 = t113;
                    }
                    uint8_t t114 = gm_l13;
                    gm_l11 = t114;
                } else {
                    gm_l11 = ((uint8_t)0);
                }
                uint8_t t115 = gm_l11;
                gm_l8 = t115;
            }
            uint8_t t116 = gm_l8;
            gm_l7 = t116;
            goto gm_lb9;
        }
gm_lb12:;
        {
            gm_l7 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb13:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 560, 5);
    }
gm_lb9:;
    uint8_t t117 = gm_l7;
    F.ret = t117;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_declaration_starts_at_mp730g1_c(void * a0, uint64_t a1, gm_t3fcbuehh3bs2 a2) { return gm_f_declaration_starts_at_mp730g1(a0, a1, &a2); }
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_emit_ekvv703 F;
    void * gm_l0; /* lx */
    gm_t3fcbuehh3bs2 gm_l1; /* kind */
    uint64_t gm_l2; /* lo */
    uint64_t gm_l3; /* hi */
    gm_tl874t2atnlh3 gm_l4; /* here */
    gm_t9qkh0rsooc8d gm_l5; /* c */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 504u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_taari1s0m51a7 gm_l7;
    void * t12 = gm_l0;
    uint64_t t13 = gm_l2;
    uint64_t t14 = gm_l3;
    gm_tl874t2atnlh3 t15 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t12, t13, t14));
    gm_l4 = t15;
    {
        {
            gm_taari1s0m51a7 t16 = gm_f_closing_na3a1ur(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            gm_l7 = t16;
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t18 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l7));
            gm_l5 = t18;
            void * t19 = gm_l0;
            gm_t9qkh0rsooc8d t20 = gm_l5;
            gm_t9qkh0rsooc8d t21 = gm_f_closed_kind_830dbi1(t20);
            uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&t21));
            uint64_t t23 = (uint64_t)t22;
            uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t19) + 160) + (uintptr_t)t23 * 8));
            uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
            if (t25) {
                void * t26 = gm_l0;
                uint64_t t27 = gm_l2;
                uint64_t t28 = gm_l3;
                gm_t9qkh0rsooc8d t29 = gm_l5;
                gm_b16_8 t30 = gm_f_punct_text_ov4r40u(t29);
                gm_tnpifv20irnph t31;
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
                gm_b16_8 t32 = gm_f_format_daod35i((void *)NULL, cx, NULL, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_b0_1 t34 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t26, t27, t28, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t35 = gm_l0;
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t35) + 224));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t37) + 120) + 8));
            uint8_t t39 = (t38 > ((uint64_t)0ULL));
            if (!t39) {
                goto gm_lb4;
            }
            void * t40 = gm_l0;
            uint64_t t41 = gm_l2;
            uint8_t t42 = gm_f_declaration_starts_at_mp730g1(t40, t41, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            if (!t42) {
                goto gm_lb4;
            }
            void * t43 = gm_l0;
            uint64_t t44 = gm_l2;
            gm_b0_1 t45 = gm_f_close_all_brackets_bql4j88((void *)NULL, cx, NULL, t43, t44);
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
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
            if (!t47) {
                goto gm_lb6;
            }
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)62ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = gm_l0;
            gm_tl874t2atnlh3 t51 = gm_l4;
            gm_t9qkh0rsooc8d t52;
            GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
            gm_b0_1 t53 = gm_f_open_bracket_3kcj4k8((void *)NULL, cx, NULL, t50, t52, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb6:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
            if (!t55) {
                goto gm_lb7;
            }
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)64ULL));
            if (!t57) {
                goto gm_lb7;
            }
            void * t58 = gm_l0;
            gm_tl874t2atnlh3 t59 = gm_l4;
            gm_t9qkh0rsooc8d t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)1ULL));
            gm_b0_1 t61 = gm_f_open_bracket_3kcj4k8((void *)NULL, cx, NULL, t58, t60, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb7:;
        {
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
            if (!t63) {
                goto gm_lb8;
            }
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)66ULL));
            if (!t65) {
                goto gm_lb8;
            }
            void * t66 = gm_l0;
            gm_tl874t2atnlh3 t67 = gm_l4;
            gm_t9qkh0rsooc8d t68;
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)2ULL));
            gm_b0_1 t69 = gm_f_open_bracket_3kcj4k8((void *)NULL, cx, NULL, t66, t68, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb8:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
            if (!t71) {
                goto gm_lb9;
            }
            gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
            gm_l6 = t72;
            gm_t9qkh0rsooc8d t73 = gm_l6;
            gm_t9qkh0rsooc8d t74;
            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)63ULL));
            gm_t9qkh0rsooc8d t75;
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)65ULL));
            gm_t9qkh0rsooc8d t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)67ULL));
            gm_tk22flr9mh3ql t77;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 0), t74);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 1), t75);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 2), t76);
            uint8_t t78 = 0;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 0, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 1, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 2, ((uint8_t *)&t73))) t78 = 1;
            uint8_t t79 = (uint8_t)(t78);
            if (!t79) {
                goto gm_lb9;
            }
            void * t80 = gm_l0;
            gm_t9qkh0rsooc8d t81 = gm_l6;
            gm_tl874t2atnlh3 t82 = gm_l4;
            gm_b0_1 t83 = gm_f_close_bracket_tbjprpe((void *)NULL, cx, NULL, t80, t81, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb9:;
        {
            goto gm_lb5;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 541, 5);
    }
gm_lb5:;
    {
        void * t84 = gm_l0;
        void * t85 = (void *)(((uint8_t *)t84) + 40);
        gm_tl874t2atnlh3 t86 = gm_l4;
        gm_t3fcbuehh3bs2 t87 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l1));
        gm_tm4pc0emhrv1g t88;
        GM_ST(uint32_t, (uint8_t *)&t88 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t88 + 0), t87);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t88 + 32), t86);
        gm_b0_1 t89 = gm_f_push_pnf14h1((void *)NULL, cx, NULL, t85, &t88);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_emit_ekvv703 F;
    void * gm_l0; /* lx */
    gm_t3fcbuehh3bs2 gm_l1; /* kind */
    uint64_t gm_l2; /* lo */
    uint64_t gm_l3; /* hi */
    gm_tl874t2atnlh3 gm_l4; /* here */
    gm_t9qkh0rsooc8d gm_l5; /* c */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 504u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_taari1s0m51a7 gm_l7;
    void * t12 = gm_l0;
    uint64_t t13 = gm_l2;
    uint64_t t14 = gm_l3;
    gm_tl874t2atnlh3 t15 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t12, t13, t14));
    gm_l4 = t15;
    {
        {
            gm_taari1s0m51a7 t16 = gm_f_closing_na3a1ur(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            gm_l7 = t16;
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t18 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l7));
            gm_l5 = t18;
            void * t19 = gm_l0;
            gm_t9qkh0rsooc8d t20 = gm_l5;
            gm_t9qkh0rsooc8d t21 = gm_f_closed_kind_830dbi1(t20);
            uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&t21));
            uint64_t t23 = (uint64_t)t22;
            uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t19) + 160) + (uintptr_t)t23 * 8));
            uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
            if (t25) {
                void * t26 = gm_l0;
                uint64_t t27 = gm_l2;
                uint64_t t28 = gm_l3;
                gm_t9qkh0rsooc8d t29 = gm_l5;
                gm_b16_8 t30 = gm_f_punct_text_ov4r40u(t29);
                gm_tnpifv20irnph t31;
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
                gm_b16_8 t32 = gm_f_format_daod35i_s3ehn79((void *)NULL, cx, NULL, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_b0_1 t34 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t26, t27, t28, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t35 = gm_l0;
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t35) + 224));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t37) + 120) + 8));
            uint8_t t39 = (t38 > ((uint64_t)0ULL));
            if (!t39) {
                goto gm_lb4;
            }
            void * t40 = gm_l0;
            uint64_t t41 = gm_l2;
            uint8_t t42 = gm_f_declaration_starts_at_mp730g1(t40, t41, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            if (!t42) {
                goto gm_lb4;
            }
            void * t43 = gm_l0;
            uint64_t t44 = gm_l2;
            gm_b0_1 t45 = gm_f_close_all_brackets_bql4j88_s3ehn79((void *)NULL, cx, NULL, t43, t44);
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
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
            if (!t47) {
                goto gm_lb6;
            }
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)62ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = gm_l0;
            gm_tl874t2atnlh3 t51 = gm_l4;
            gm_t9qkh0rsooc8d t52;
            GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
            gm_b0_1 t53 = gm_f_open_bracket_3kcj4k8_s3ehn79((void *)NULL, cx, NULL, t50, t52, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb6:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
            if (!t55) {
                goto gm_lb7;
            }
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)64ULL));
            if (!t57) {
                goto gm_lb7;
            }
            void * t58 = gm_l0;
            gm_tl874t2atnlh3 t59 = gm_l4;
            gm_t9qkh0rsooc8d t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)1ULL));
            gm_b0_1 t61 = gm_f_open_bracket_3kcj4k8_s3ehn79((void *)NULL, cx, NULL, t58, t60, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb7:;
        {
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
            if (!t63) {
                goto gm_lb8;
            }
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)66ULL));
            if (!t65) {
                goto gm_lb8;
            }
            void * t66 = gm_l0;
            gm_tl874t2atnlh3 t67 = gm_l4;
            gm_t9qkh0rsooc8d t68;
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)2ULL));
            gm_b0_1 t69 = gm_f_open_bracket_3kcj4k8_s3ehn79((void *)NULL, cx, NULL, t66, t68, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb8:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
            if (!t71) {
                goto gm_lb9;
            }
            gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
            gm_l6 = t72;
            gm_t9qkh0rsooc8d t73 = gm_l6;
            gm_t9qkh0rsooc8d t74;
            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)63ULL));
            gm_t9qkh0rsooc8d t75;
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)65ULL));
            gm_t9qkh0rsooc8d t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)67ULL));
            gm_tk22flr9mh3ql t77;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 0), t74);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 1), t75);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 2), t76);
            uint8_t t78 = 0;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 0, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 1, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 2, ((uint8_t *)&t73))) t78 = 1;
            uint8_t t79 = (uint8_t)(t78);
            if (!t79) {
                goto gm_lb9;
            }
            void * t80 = gm_l0;
            gm_t9qkh0rsooc8d t81 = gm_l6;
            gm_tl874t2atnlh3 t82 = gm_l4;
            gm_b0_1 t83 = gm_f_close_bracket_tbjprpe_s3ehn79((void *)NULL, cx, NULL, t80, t81, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb9:;
        {
            goto gm_lb5;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 541, 5);
    }
gm_lb5:;
    {
        void * t84 = gm_l0;
        void * t85 = (void *)(((uint8_t *)t84) + 40);
        gm_tl874t2atnlh3 t86 = gm_l4;
        gm_t3fcbuehh3bs2 t87 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l1));
        gm_tm4pc0emhrv1g t88;
        GM_ST(uint32_t, (uint8_t *)&t88 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t88 + 0), t87);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t88 + 32), t86);
        gm_b0_1 t89 = gm_f_push_pnf14h1_s3ehn79((void *)NULL, cx, NULL, t85, &t88);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_emit_ekvv703 F;
    void * gm_l0; /* lx */
    gm_t3fcbuehh3bs2 gm_l1; /* kind */
    uint64_t gm_l2; /* lo */
    uint64_t gm_l3; /* hi */
    gm_tl874t2atnlh3 gm_l4; /* here */
    gm_t9qkh0rsooc8d gm_l5; /* c */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 504u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_taari1s0m51a7 gm_l7;
    void * t12 = gm_l0;
    uint64_t t13 = gm_l2;
    uint64_t t14 = gm_l3;
    gm_tl874t2atnlh3 t15 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t12, t13, t14));
    gm_l4 = t15;
    {
        {
            gm_taari1s0m51a7 t16 = gm_f_closing_na3a1ur(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            gm_l7 = t16;
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t18 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l7));
            gm_l5 = t18;
            void * t19 = gm_l0;
            gm_t9qkh0rsooc8d t20 = gm_l5;
            gm_t9qkh0rsooc8d t21 = gm_f_closed_kind_830dbi1(t20);
            uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&t21));
            uint64_t t23 = (uint64_t)t22;
            uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t19) + 160) + (uintptr_t)t23 * 8));
            uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
            if (t25) {
                void * t26 = gm_l0;
                uint64_t t27 = gm_l2;
                uint64_t t28 = gm_l3;
                gm_t9qkh0rsooc8d t29 = gm_l5;
                gm_b16_8 t30 = gm_f_punct_text_ov4r40u(t29);
                gm_tnpifv20irnph t31;
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
                gm_b16_8 t32 = gm_f_format_daod35i_s8bq5vr((void *)NULL, cx, NULL, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_b0_1 t34 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t26, t27, t28, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t35 = gm_l0;
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t35) + 224));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t37) + 120) + 8));
            uint8_t t39 = (t38 > ((uint64_t)0ULL));
            if (!t39) {
                goto gm_lb4;
            }
            void * t40 = gm_l0;
            uint64_t t41 = gm_l2;
            uint8_t t42 = gm_f_declaration_starts_at_mp730g1(t40, t41, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            if (!t42) {
                goto gm_lb4;
            }
            void * t43 = gm_l0;
            uint64_t t44 = gm_l2;
            gm_b0_1 t45 = gm_f_close_all_brackets_bql4j88_s8bq5vr((void *)NULL, cx, NULL, t43, t44);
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
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
            if (!t47) {
                goto gm_lb6;
            }
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)62ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = gm_l0;
            gm_tl874t2atnlh3 t51 = gm_l4;
            gm_t9qkh0rsooc8d t52;
            GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
            gm_b0_1 t53 = gm_f_open_bracket_3kcj4k8_s8bq5vr((void *)NULL, cx, NULL, t50, t52, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb6:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
            if (!t55) {
                goto gm_lb7;
            }
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)64ULL));
            if (!t57) {
                goto gm_lb7;
            }
            void * t58 = gm_l0;
            gm_tl874t2atnlh3 t59 = gm_l4;
            gm_t9qkh0rsooc8d t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)1ULL));
            gm_b0_1 t61 = gm_f_open_bracket_3kcj4k8_s8bq5vr((void *)NULL, cx, NULL, t58, t60, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb7:;
        {
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
            if (!t63) {
                goto gm_lb8;
            }
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)66ULL));
            if (!t65) {
                goto gm_lb8;
            }
            void * t66 = gm_l0;
            gm_tl874t2atnlh3 t67 = gm_l4;
            gm_t9qkh0rsooc8d t68;
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)2ULL));
            gm_b0_1 t69 = gm_f_open_bracket_3kcj4k8_s8bq5vr((void *)NULL, cx, NULL, t66, t68, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb8:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
            if (!t71) {
                goto gm_lb9;
            }
            gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
            gm_l6 = t72;
            gm_t9qkh0rsooc8d t73 = gm_l6;
            gm_t9qkh0rsooc8d t74;
            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)63ULL));
            gm_t9qkh0rsooc8d t75;
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)65ULL));
            gm_t9qkh0rsooc8d t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)67ULL));
            gm_tk22flr9mh3ql t77;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 0), t74);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 1), t75);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 2), t76);
            uint8_t t78 = 0;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 0, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 1, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 2, ((uint8_t *)&t73))) t78 = 1;
            uint8_t t79 = (uint8_t)(t78);
            if (!t79) {
                goto gm_lb9;
            }
            void * t80 = gm_l0;
            gm_t9qkh0rsooc8d t81 = gm_l6;
            gm_tl874t2atnlh3 t82 = gm_l4;
            gm_b0_1 t83 = gm_f_close_bracket_tbjprpe_s8bq5vr((void *)NULL, cx, NULL, t80, t81, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb9:;
        {
            goto gm_lb5;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 541, 5);
    }
gm_lb5:;
    {
        void * t84 = gm_l0;
        void * t85 = (void *)(((uint8_t *)t84) + 40);
        gm_tl874t2atnlh3 t86 = gm_l4;
        gm_t3fcbuehh3bs2 t87 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l1));
        gm_tm4pc0emhrv1g t88;
        GM_ST(uint32_t, (uint8_t *)&t88 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t88 + 0), t87);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t88 + 32), t86);
        gm_b0_1 t89 = gm_f_push_pnf14h1_s8bq5vr((void *)NULL, cx, NULL, t85, &t88);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3) {
    struct gm_fr_emit_ekvv703 F;
    void * gm_l0; /* lx */
    gm_t3fcbuehh3bs2 gm_l1; /* kind */
    uint64_t gm_l2; /* lo */
    uint64_t gm_l3; /* hi */
    gm_tl874t2atnlh3 gm_l4; /* here */
    gm_t9qkh0rsooc8d gm_l5; /* c */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 504u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_taari1s0m51a7 gm_l7;
    void * t12 = gm_l0;
    uint64_t t13 = gm_l2;
    uint64_t t14 = gm_l3;
    gm_tl874t2atnlh3 t15 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t12, t13, t14));
    gm_l4 = t15;
    {
        {
            gm_taari1s0m51a7 t16 = gm_f_closing_na3a1ur(&(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            gm_l7 = t16;
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (!t17) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t18 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l7));
            gm_l5 = t18;
            void * t19 = gm_l0;
            gm_t9qkh0rsooc8d t20 = gm_l5;
            gm_t9qkh0rsooc8d t21 = gm_f_closed_kind_830dbi1(t20);
            uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&t21));
            uint64_t t23 = (uint64_t)t22;
            uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t19) + 160) + (uintptr_t)t23 * 8));
            uint8_t t25 = ((t24 == ((uint64_t)0ULL)));
            if (t25) {
                void * t26 = gm_l0;
                uint64_t t27 = gm_l2;
                uint64_t t28 = gm_l3;
                gm_t9qkh0rsooc8d t29 = gm_l5;
                gm_b16_8 t30 = gm_f_punct_text_ov4r40u(t29);
                gm_tnpifv20irnph t31;
                GM_ST(gm_b16_8, ((uint8_t *)&t31 + 0), t30);
                gm_b16_8 t32 = gm_f_format_daod35i_sso7d0d((void *)NULL, cx, NULL, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t33 = GM_LD(gm_b16_8, ((uint8_t *)&t32));
                gm_b0_1 t34 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t26, t27, t28, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            void * t35 = gm_l0;
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t35) + 224));
            if (!t36) {
                goto gm_lb4;
            }
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, ((((uint8_t *)t37) + 120) + 8));
            uint8_t t39 = (t38 > ((uint64_t)0ULL));
            if (!t39) {
                goto gm_lb4;
            }
            void * t40 = gm_l0;
            uint64_t t41 = gm_l2;
            uint8_t t42 = gm_f_declaration_starts_at_mp730g1(t40, t41, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l1)));
            if (!t42) {
                goto gm_lb4;
            }
            void * t43 = gm_l0;
            uint64_t t44 = gm_l2;
            gm_b0_1 t45 = gm_f_close_all_brackets_bql4j88_sso7d0d((void *)NULL, cx, NULL, t43, t44);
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
            uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
            if (!t47) {
                goto gm_lb6;
            }
            uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t49 = (uint8_t)(t48 == ((uint8_t)62ULL));
            if (!t49) {
                goto gm_lb6;
            }
            void * t50 = gm_l0;
            gm_tl874t2atnlh3 t51 = gm_l4;
            gm_t9qkh0rsooc8d t52;
            GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)0ULL));
            gm_b0_1 t53 = gm_f_open_bracket_3kcj4k8_sso7d0d((void *)NULL, cx, NULL, t50, t52, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb6:;
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
            if (!t55) {
                goto gm_lb7;
            }
            uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)64ULL));
            if (!t57) {
                goto gm_lb7;
            }
            void * t58 = gm_l0;
            gm_tl874t2atnlh3 t59 = gm_l4;
            gm_t9qkh0rsooc8d t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)1ULL));
            gm_b0_1 t61 = gm_f_open_bracket_3kcj4k8_sso7d0d((void *)NULL, cx, NULL, t58, t60, t59);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb7:;
        {
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
            if (!t63) {
                goto gm_lb8;
            }
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)&gm_l1) + 8) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)66ULL));
            if (!t65) {
                goto gm_lb8;
            }
            void * t66 = gm_l0;
            gm_tl874t2atnlh3 t67 = gm_l4;
            gm_t9qkh0rsooc8d t68;
            GM_ST(uint8_t, ((uint8_t *)&t68 + 0), ((uint8_t)2ULL));
            gm_b0_1 t69 = gm_f_open_bracket_3kcj4k8_sso7d0d((void *)NULL, cx, NULL, t66, t68, t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb8:;
        {
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
            if (!t71) {
                goto gm_lb9;
            }
            gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
            gm_l6 = t72;
            gm_t9qkh0rsooc8d t73 = gm_l6;
            gm_t9qkh0rsooc8d t74;
            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)63ULL));
            gm_t9qkh0rsooc8d t75;
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)65ULL));
            gm_t9qkh0rsooc8d t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)67ULL));
            gm_tk22flr9mh3ql t77;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 0), t74);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 1), t75);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 2), t76);
            uint8_t t78 = 0;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 0, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 1, ((uint8_t *)&t73))) t78 = 1;
            if (gm_eqv3tj1pu43g(((uint8_t *)&t77) + 2, ((uint8_t *)&t73))) t78 = 1;
            uint8_t t79 = (uint8_t)(t78);
            if (!t79) {
                goto gm_lb9;
            }
            void * t80 = gm_l0;
            gm_t9qkh0rsooc8d t81 = gm_l6;
            gm_tl874t2atnlh3 t82 = gm_l4;
            gm_b0_1 t83 = gm_f_close_bracket_tbjprpe_sso7d0d((void *)NULL, cx, NULL, t80, t81, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb5;
        }
gm_lb9:;
        {
            goto gm_lb5;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 541, 5);
    }
gm_lb5:;
    {
        void * t84 = gm_l0;
        void * t85 = (void *)(((uint8_t *)t84) + 40);
        gm_tl874t2atnlh3 t86 = gm_l4;
        gm_t3fcbuehh3bs2 t87 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l1));
        gm_tm4pc0emhrv1g t88;
        GM_ST(uint32_t, (uint8_t *)&t88 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t88 + 0), t87);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t88 + 32), t86);
        gm_b0_1 t89 = gm_f_push_pnf14h1_sso7d0d((void *)NULL, cx, NULL, t85, &t88);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_t6ofeqo2h242p gm_f_flavors_qsu4oq0(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_flavors_qsu4oq0 F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t6ofeqo2h242p gm_l1;
    {
        {
            uint8_t t6 = gm_l0;
            uint8_t t7 = ((t6 == ((uint8_t)43ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t8;
            GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)0ULL));
            gm_t9qkh0rsooc8d t9;
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)23ULL));
            gm_t9qkh0rsooc8d t10;
            GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)10ULL));
            gm_t9qkh0rsooc8d t11;
            GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)14ULL));
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)18ULL));
            gm_t9qkh0rsooc8d t13;
            GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)33ULL));
            gm_t9qkh0rsooc8d t14;
            GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)37ULL));
            gm_t6ofeqo2h242p t15;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 0), t8);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 1), t9);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 2), t10);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 3), t11);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 4), t12);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 5), t13);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t15 + 6), t14);
            gm_l1 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = gm_l0;
            uint8_t t17 = ((t16 == ((uint8_t)45ULL)));
            if (!t17) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t18;
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)1ULL));
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)24ULL));
            gm_t9qkh0rsooc8d t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)11ULL));
            gm_t9qkh0rsooc8d t21;
            GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)15ULL));
            gm_t9qkh0rsooc8d t22;
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)19ULL));
            gm_t9qkh0rsooc8d t23;
            GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)34ULL));
            gm_t9qkh0rsooc8d t24;
            GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)38ULL));
            gm_t6ofeqo2h242p t25;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 0), t18);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 1), t19);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 2), t20);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 3), t21);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 4), t22);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 5), t23);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t25 + 6), t24);
            gm_l1 = t25;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_t9qkh0rsooc8d t26;
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
            gm_t9qkh0rsooc8d t27;
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)25ULL));
            gm_t9qkh0rsooc8d t28;
            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)12ULL));
            gm_t9qkh0rsooc8d t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)16ULL));
            gm_t9qkh0rsooc8d t30;
            GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)20ULL));
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)35ULL));
            gm_t9qkh0rsooc8d t32;
            GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)39ULL));
            gm_t6ofeqo2h242p t33;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 0), t26);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 1), t27);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 2), t28);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 3), t29);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 4), t30);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 5), t31);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 6), t32);
            gm_l1 = t33;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 512, 36);
    }
gm_lb1:;
    gm_t6ofeqo2h242p t34 = gm_l1;
    F.ret = t34;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_inline_comment_end_8i5h1eq(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_inline_comment_end_8i5h1eq F;
    gm_b16_8 gm_l0; /* s */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* i */
    int32_t gm_l3; /* depth */
    uint8_t gm_l4; /* b */
    gm_tqs5p4n2tq19v gm_l5; /* next */
    GM_STACK_CHECK_SHALLOW(&F, 311u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l6;
    gm_tqs5p4n2tq19v gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    uint64_t t9 = gm_l1;
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)2ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 610, 10);
    uint64_t t12 = r10;
    gm_l2 = t12;
    gm_l3 = ((int32_t)1LL);
    {
        for (;;) {
            int32_t t13 = gm_l3;
            uint8_t t14 = (t13 > ((int32_t)0LL));
            if (!t14) {
                goto gm_lb1;
            }
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t17 = gm_l2;
                uint8_t t18 = (t17 < t16);
                if (t18) {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t17 * 1));
                    gm_tqs5p4n2tq19v t20;
                    GM_ST(uint8_t, ((uint8_t *)&t20), t19);
                    ((uint8_t *)&t20)[1] = 1;
                    gm_l6 = t20;
                } else {
                    gm_tqs5p4n2tq19v t21;
                    memset(&t21, 0, sizeof t21);
                    gm_l6 = t21;
                }
                gm_tqs5p4n2tq19v t22 = gm_l6;
                gm_l7 = t22;
                uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
                if (t23) {
                    uint8_t t24 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    gm_l4 = t24;
                } else {
                    gm_tf5srh4mp4b3i t25;
                    memset(&t25, 0, sizeof t25);
                    F.ret = t25;
                    goto gm_fret;
                }
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t28 = gm_l2;
                uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
                if (o30) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 614, 23);
                uint64_t t31 = r29;
                uint8_t t32 = (t31 < t27);
                if (t32) {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t31 * 1));
                    gm_tqs5p4n2tq19v t34;
                    GM_ST(uint8_t, ((uint8_t *)&t34), t33);
                    ((uint8_t *)&t34)[1] = 1;
                    gm_l8 = t34;
                } else {
                    gm_tqs5p4n2tq19v t35;
                    memset(&t35, 0, sizeof t35);
                    gm_l8 = t35;
                }
                gm_tqs5p4n2tq19v t36 = gm_l8;
                gm_l5 = t36;
                {
                    {
                        uint8_t t37 = gm_l4;
                        uint8_t t38 = ((t37 == ((uint8_t)47ULL)));
                        if (!t38) {
                            goto gm_lb5;
                        }
                        gm_tqs5p4n2tq19v t39 = gm_l5;
                        gm_tqs5p4n2tq19v t40;
                        GM_ST(uint8_t, ((uint8_t *)&t40), ((uint8_t)42ULL));
                        ((uint8_t *)&t40)[1] = 1;
                        uint8_t t41 = (gm_eqb44cb3cf1n(((uint8_t *)&t39), ((uint8_t *)&t40)));
                        if (!t41) {
                            goto gm_lb5;
                        }
                        int32_t t42 = gm_l3;
                        int32_t r43; bool o44 = __builtin_add_overflow(t42, ((int32_t)1LL), &r43);
                        if (o44) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 616, 13);
                        int32_t t45 = r43;
                        gm_l3 = t45;
                        uint64_t t46 = gm_l2;
                        uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)2ULL), &r47);
                        if (o48) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 617, 13);
                        uint64_t t49 = r47;
                        gm_l2 = t49;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            uint8_t t50 = gm_l4;
                            uint8_t t51 = ((t50 == ((uint8_t)42ULL)));
                            if (!t51) {
                                goto gm_lb7;
                            }
                            gm_tqs5p4n2tq19v t52 = gm_l5;
                            gm_tqs5p4n2tq19v t53;
                            GM_ST(uint8_t, ((uint8_t *)&t53), ((uint8_t)47ULL));
                            ((uint8_t *)&t53)[1] = 1;
                            uint8_t t54 = (gm_eqb44cb3cf1n(((uint8_t *)&t52), ((uint8_t *)&t53)));
                            if (!t54) {
                                goto gm_lb7;
                            }
                            int32_t t55 = gm_l3;
                            int32_t r56; bool o57 = __builtin_sub_overflow(t55, ((int32_t)1LL), &r56);
                            if (o57) gm_trap("integer overflow in `-`", gm_srcvmmksi0829pa, 619, 13);
                            int32_t t58 = r56;
                            gm_l3 = t58;
                            uint64_t t59 = gm_l2;
                            uint64_t r60; bool o61 = __builtin_add_overflow(t59, ((uint64_t)2ULL), &r60);
                            if (o61) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 620, 13);
                            uint64_t t62 = r60;
                            gm_l2 = t62;
                            goto gm_lb6;
                        }
gm_lb7:;
                        uint8_t t63 = gm_l4;
                        gm_tqs5p4n2tq19v t64;
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)10ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 1), ((uint8_t)13ULL));
                        uint8_t t65 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 0, ((uint8_t *)&t63))) t65 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 1, ((uint8_t *)&t63))) t65 = 1;
                        uint8_t t66 = (uint8_t)(t65);
                        if (t66) {
                            gm_tf5srh4mp4b3i t67;
                            memset(&t67, 0, sizeof t67);
                            F.ret = t67;
                            goto gm_fret;
                        } else {
                            uint64_t t68 = gm_l2;
                            uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
                            if (o70) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 624, 13);
                            uint64_t t71 = r69;
                            gm_l2 = t71;
                        }
                    }
gm_lb6:;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t72 = gm_l2;
    gm_tf5srh4mp4b3i t73;
    GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t73 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t73), t72);
    ((uint8_t *)&t73)[8] = 1;
    F.ret = t73;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_ascii_space_t2ltvst(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unicode_space_b2m9rku(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unicode_space_b2m9rku F;
    uint32_t gm_l0; /* c */
    uint32_t gm_l1; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint32_t t2 = gm_l0;
    gm_tu4r32bi6mhcq t3;
    GM_ST(uint32_t, ((uint8_t *)&t3 + 0), ((uint32_t)133ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 4), ((uint32_t)160ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 8), ((uint32_t)5760ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 12), ((uint32_t)8232ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 16), ((uint32_t)8233ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 20), ((uint32_t)8239ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 24), ((uint32_t)8287ULL));
    GM_ST(uint32_t, ((uint8_t *)&t3 + 28), ((uint32_t)12288ULL));
    uint8_t t4 = 0;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 0, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 4, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 8, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 12, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 16, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 20, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 24, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eq467d5cm1d5(((uint8_t *)&t3) + 28, ((uint8_t *)&t2))) t4 = 1;
    uint8_t t5 = (uint8_t)(t4);
    if (t5) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint32_t t6 = gm_l0;
        gm_l1 = t6;
        uint32_t t7 = gm_l1;
        uint8_t t8 = (((uint32_t)8192ULL) <= t7);
        if (t8) {
            uint32_t t9 = gm_l1;
            uint8_t t10 = (t9 <= ((uint32_t)8202ULL));
            gm_l3 = t10;
        } else {
            gm_l3 = ((uint8_t)0);
        }
        uint8_t t11 = gm_l3;
        gm_l2 = t11;
    }
    uint8_t t12 = gm_l2;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) void gm_f_lex_dc8mbmf(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
extern __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
extern __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
extern __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_lex_recovering_obo2892(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_lex_recovering_obo2892 F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_t2792tsg5eg72 t7;
        gm_f_diagnostics_n3kkhf4((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    {
        uint32_t t8 = gm_l0;
        gm_b16_8 t9 = gm_l1;
        void * t10 = (void *)((uint8_t *)&F.l3);
        gm_tmedovnrnumn6 t11;
        gm_f_new_lexer_dm12g12((void *)&t11, (void *)NULL, cx, NULL, t8, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t11;
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l4);
        gm_f_run_v26is74((void *)&F.l5, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t13 = (void *)((uint8_t *)&F.l3);
    uint8_t t14 = gm_f_has_errors_if7ai0m(t13);
    uint8_t t15 = (uint8_t)!t14;
    if (t15) {
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l6 = t16;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t17 = gm_l7;
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t19 = (t17 < t18);
                if (!t19) {
                    goto gm_lb1;
                }
                {
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t22 = gm_l7;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)t20) + (uintptr_t)t22 * 184), 184);
                            }
                            {
                                void * t23 = gm_l2;
                                gm_b0_1 t24 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t23, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 30, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t25 = gm_l7;
                uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t26;
            }
        }
gm_lb1:;
        memmove(gm_out, ((uint8_t *)&F.l5), 120);
        goto gm_fdone;
    }
    {
        uint32_t t27 = gm_l0;
        gm_b16_8 t28 = gm_l1;
        void * t29 = gm_l2;
        gm_tmedovnrnumn6 t30;
        gm_f_new_lexer_dm12g12((void *)&t30, (void *)NULL, cx, NULL, t27, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t30;
    }
    GM_ST(uint8_t, (((uint8_t *)&F.l9) + 224), ((uint8_t)1));
    {
        void * t31 = (void *)((uint8_t *)&F.l9);
        gm_f_run_v26is74((void *)&(*(gm_tr8dvlu9ik4gj *)gm_out), (void *)NULL, cx, NULL, t31);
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
inline __attribute__((aligned(4))) void gm_f_lex_recovering_obo2892_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_lex_recovering_obo2892 F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 743u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_t2792tsg5eg72 t7;
        gm_f_diagnostics_n3kkhf4_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    {
        uint32_t t8 = gm_l0;
        gm_b16_8 t9 = gm_l1;
        void * t10 = (void *)((uint8_t *)&F.l3);
        gm_tmedovnrnumn6 t11;
        gm_f_new_lexer_dm12g12_sso7d0d((void *)&t11, (void *)NULL, cx, NULL, t8, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t11;
    }
    {
        void * t12 = (void *)((uint8_t *)&F.l4);
        gm_f_run_v26is74_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t13 = (void *)((uint8_t *)&F.l3);
    uint8_t t14 = gm_f_has_errors_if7ai0m(t13);
    uint8_t t15 = (uint8_t)!t14;
    if (t15) {
        gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l6 = t16;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t17 = gm_l7;
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t19 = (t17 < t18);
                if (!t19) {
                    goto gm_lb1;
                }
                {
                    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t22 = gm_l7;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l8), (((uint8_t *)t20) + (uintptr_t)t22 * 184), 184);
                            }
                            {
                                void * t23 = gm_l2;
                                gm_b0_1 t24 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t23, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 30, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t25 = gm_l7;
                uint64_t t26 = (uint64_t)((uint64_t)t25 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t26;
            }
        }
gm_lb1:;
        memmove(gm_out, ((uint8_t *)&F.l5), 120);
        goto gm_fdone;
    }
    {
        uint32_t t27 = gm_l0;
        gm_b16_8 t28 = gm_l1;
        void * t29 = gm_l2;
        gm_tmedovnrnumn6 t30;
        gm_f_new_lexer_dm12g12_sso7d0d((void *)&t30, (void *)NULL, cx, NULL, t27, t28, t29);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t30;
    }
    GM_ST(uint8_t, (((uint8_t *)&F.l9) + 224), ((uint8_t)1));
    {
        void * t31 = (void *)((uint8_t *)&F.l9);
        gm_f_run_v26is74_sso7d0d((void *)&(*(gm_tr8dvlu9ik4gj *)gm_out), (void *)NULL, cx, NULL, t31);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_lex_token_h8g44s4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* next */
    gm_b16_8 gm_l4; /* name */
    gm_t3fcbuehh3bs2 gm_l5; /* kind */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 596u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l7;
    gm_t9qkh0rsooc8d gm_l8;
    gm_taari1s0m51a7 gm_l9;
    void * t25 = gm_l0;
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
    gm_l2 = t26;
    {
        {
            {
                {
                    uint8_t t27 = gm_l1;
                    uint8_t t28 = (t27 >= ((uint8_t)97ULL));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    uint8_t t29 = (t27 <= ((uint8_t)122ULL));
                    if (!t29) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t30 = gm_l1;
                    uint8_t t31 = (t30 >= ((uint8_t)65ULL));
                    if (!t31) {
                        goto gm_lb5;
                    }
                    uint8_t t32 = (t30 <= ((uint8_t)90ULL));
                    if (!t32) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t33 = gm_l1;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    if (!t34) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t35 = gm_l0;
            gm_b0_1 t36 = gm_f_lex_word_9li16te((void *)NULL, cx, NULL, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t37 = gm_l1;
            uint8_t t38 = (t37 >= ((uint8_t)48ULL));
            if (!t38) {
                goto gm_lb7;
            }
            uint8_t t39 = (t37 <= ((uint8_t)57ULL));
            if (!t39) {
                goto gm_lb7;
            }
            void * t40 = gm_l0;
            gm_b0_1 t41 = gm_f_lex_number_9j9sdfi((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t42 = gm_l1;
            uint8_t t43 = ((t42 == ((uint8_t)34ULL)));
            if (!t43) {
                goto gm_lb8;
            }
            void * t44 = gm_l0;
            uint64_t t45 = gm_l2;
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
            gm_b0_1 t47 = gm_f_lex_string_bcdbdjm((void *)NULL, cx, NULL, t44, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t48 = gm_l1;
            uint8_t t49 = ((t48 == ((uint8_t)96ULL)));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = gm_l0;
            gm_b0_1 t51 = gm_f_lex_raw_string_uf6bd4g((void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t52 = gm_l1;
            uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
            if (!t53) {
                goto gm_lb10;
            }
            void * t54 = gm_l0;
            gm_tqs5p4n2tq19v t55 = gm_f_peek_at_74p8lkq(t54, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t56;
            GM_ST(uint8_t, ((uint8_t *)&t56), ((uint8_t)92ULL));
            ((uint8_t *)&t56)[1] = 1;
            uint8_t t57 = (gm_eqb44cb3cf1n(((uint8_t *)&t55), ((uint8_t *)&t56)));
            if (!t57) {
                goto gm_lb10;
            }
            void * t58 = gm_l0;
            gm_b0_1 t59 = gm_f_lex_line_string_tbbaaer((void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t60 = gm_l1;
            uint8_t t61 = ((t60 == ((uint8_t)39ULL)));
            if (!t61) {
                goto gm_lb11;
            }
            void * t62 = gm_l0;
            gm_b0_1 t63 = gm_f_lex_char_4qk4vjp((void *)NULL, cx, NULL, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t64 = gm_l1;
            uint8_t t65 = ((t64 == ((uint8_t)59ULL)));
            if (!t65) {
                goto gm_lb12;
            }
            void * t66 = gm_l0;
            void * t67 = gm_l0;
            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
            uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
            if (o70) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 268, 13);
            uint64_t t71 = r69;
            GM_ST(uint64_t, (((uint8_t *)t66) + 24), t71);
            void * t72 = gm_l0;
            gm_t9qkh0rsooc8d t73;
            GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)58ULL));
            uint64_t t74 = gm_l2;
            void * t75 = gm_l0;
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
            gm_t3fcbuehh3bs2 t77;
            GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t77 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 8), t73);
            gm_b0_1 t78 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t72, &t77, t74, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            {
                {
                    uint8_t t79 = gm_l1;
                    uint8_t t80 = ((t79 == ((uint8_t)64ULL)));
                    if (!t80) {
                        goto gm_lb15;
                    }
                    goto gm_lb14;
                }
gm_lb15:;
                {
                    uint8_t t81 = gm_l1;
                    uint8_t t82 = ((t81 == ((uint8_t)35ULL)));
                    if (!t82) {
                        goto gm_lb16;
                    }
                    goto gm_lb14;
                }
gm_lb16:;
                goto gm_lb13;
            }
gm_lb14:;
            void * t83 = gm_l0;
            void * t84 = gm_l0;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)t84) + 24));
            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
            if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 272, 13);
            uint64_t t88 = r86;
            GM_ST(uint64_t, (((uint8_t *)t83) + 24), t88);
            void * t89 = gm_l0;
            gm_tqs5p4n2tq19v t90 = gm_f_peek_72bostn(t89);
            gm_l7 = t90;
            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (t91) {
                uint8_t t92 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                gm_l3 = t92;
            } else {
                gm_l3 = ((uint8_t)0ULL);
            }
            uint8_t t93 = gm_l3;
            uint8_t t94 = gm_f_is_ident_start_rjefpfm(t93);
            if (t94) {
                void * t95 = gm_l0;
                gm_b16_8 t96 = gm_f_scan_ident_h1b2n4u(t95);
                gm_l4 = t96;
                uint8_t t97 = gm_l1;
                uint8_t t98 = ((t97 == ((uint8_t)64ULL)));
                if (t98) {
                    gm_b16_8 t99 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)6ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t99);
                } else {
                    gm_b16_8 t100 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)7ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t100);
                }
                void * t101 = gm_l0;
                uint64_t t102 = gm_l2;
                void * t103 = gm_l0;
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)t103) + 24));
                gm_b0_1 t105 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t101, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l5)), t102, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t106 = gm_l0;
                uint8_t t107 = gm_l1;
                uint8_t t108 = ((t107 == ((uint8_t)64ULL)));
                if (t108) {
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)48ULL));
                    gm_l8 = t109;
                } else {
                    gm_t9qkh0rsooc8d t110;
                    GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)49ULL));
                    gm_l8 = t110;
                }
                gm_t9qkh0rsooc8d t111 = gm_l8;
                uint64_t t112 = gm_l2;
                void * t113 = gm_l0;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                gm_t3fcbuehh3bs2 t115;
                GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t115 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)8ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t115 + 8), t111);
                gm_b0_1 t116 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t106, &t115, t112, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb13:;
        {
            {
                {
                    uint8_t t117 = gm_l1;
                    uint8_t t118 = ((t117 == ((uint8_t)61ULL)));
                    if (!t118) {
                        goto gm_lb19;
                    }
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    uint8_t t119 = gm_l1;
                    uint8_t t120 = ((t119 == ((uint8_t)33ULL)));
                    if (!t120) {
                        goto gm_lb20;
                    }
                    goto gm_lb18;
                }
gm_lb20:;
                goto gm_lb17;
            }
gm_lb18:;
            void * t121 = gm_l0;
            gm_tqs5p4n2tq19v t122 = gm_f_peek_at_74p8lkq(t121, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t123;
            GM_ST(uint8_t, ((uint8_t *)&t123), ((uint8_t)61ULL));
            ((uint8_t *)&t123)[1] = 1;
            uint8_t t124 = (gm_eqb44cb3cf1n(((uint8_t *)&t122), ((uint8_t *)&t123)));
            if (!t124) {
                goto gm_lb17;
            }
            void * t125 = gm_l0;
            uint8_t t126 = gm_l1;
            gm_b0_1 t127 = gm_f_c_equality_u566nc4((void *)NULL, cx, NULL, t125, t126);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb17:;
        {
            {
                {
                    void * t128 = gm_l0;
                    gm_taari1s0m51a7 t129 = gm_f_scan_punct_ecrh51c(t128);
                    gm_l9 = t129;
                    uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                    if (!t130) {
                        goto gm_lb23;
                    }
                    gm_t9qkh0rsooc8d t131 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
                    gm_l6 = t131;
                    void * t132 = gm_l0;
                    gm_t9qkh0rsooc8d t133 = gm_l6;
                    uint64_t t134 = gm_l2;
                    void * t135 = gm_l0;
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)t135) + 24));
                    gm_t3fcbuehh3bs2 t137;
                    GM_ST(uint8_t, (uint8_t *)&t137 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t137 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t137 + 8), t133);
                    gm_b0_1 t138 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t132, &t137, t134, t136);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb22;
                }
gm_lb23:;
                void * t139 = gm_l0;
                gm_b0_1 t140 = gm_f_unexpected_char_r3t8d4c((void *)NULL, cx, NULL, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb22:;
            goto gm_lb1;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 260, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_lex_token_h8g44s4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* next */
    gm_b16_8 gm_l4; /* name */
    gm_t3fcbuehh3bs2 gm_l5; /* kind */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 596u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l7;
    gm_t9qkh0rsooc8d gm_l8;
    gm_taari1s0m51a7 gm_l9;
    void * t25 = gm_l0;
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
    gm_l2 = t26;
    {
        {
            {
                {
                    uint8_t t27 = gm_l1;
                    uint8_t t28 = (t27 >= ((uint8_t)97ULL));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    uint8_t t29 = (t27 <= ((uint8_t)122ULL));
                    if (!t29) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t30 = gm_l1;
                    uint8_t t31 = (t30 >= ((uint8_t)65ULL));
                    if (!t31) {
                        goto gm_lb5;
                    }
                    uint8_t t32 = (t30 <= ((uint8_t)90ULL));
                    if (!t32) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t33 = gm_l1;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    if (!t34) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t35 = gm_l0;
            gm_b0_1 t36 = gm_f_lex_word_9li16te_s3ehn79((void *)NULL, cx, NULL, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t37 = gm_l1;
            uint8_t t38 = (t37 >= ((uint8_t)48ULL));
            if (!t38) {
                goto gm_lb7;
            }
            uint8_t t39 = (t37 <= ((uint8_t)57ULL));
            if (!t39) {
                goto gm_lb7;
            }
            void * t40 = gm_l0;
            gm_b0_1 t41 = gm_f_lex_number_9j9sdfi_s3ehn79((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t42 = gm_l1;
            uint8_t t43 = ((t42 == ((uint8_t)34ULL)));
            if (!t43) {
                goto gm_lb8;
            }
            void * t44 = gm_l0;
            uint64_t t45 = gm_l2;
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
            gm_b0_1 t47 = gm_f_lex_string_bcdbdjm_s3ehn79((void *)NULL, cx, NULL, t44, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t48 = gm_l1;
            uint8_t t49 = ((t48 == ((uint8_t)96ULL)));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = gm_l0;
            gm_b0_1 t51 = gm_f_lex_raw_string_uf6bd4g_s3ehn79((void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t52 = gm_l1;
            uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
            if (!t53) {
                goto gm_lb10;
            }
            void * t54 = gm_l0;
            gm_tqs5p4n2tq19v t55 = gm_f_peek_at_74p8lkq(t54, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t56;
            GM_ST(uint8_t, ((uint8_t *)&t56), ((uint8_t)92ULL));
            ((uint8_t *)&t56)[1] = 1;
            uint8_t t57 = (gm_eqb44cb3cf1n(((uint8_t *)&t55), ((uint8_t *)&t56)));
            if (!t57) {
                goto gm_lb10;
            }
            void * t58 = gm_l0;
            gm_b0_1 t59 = gm_f_lex_line_string_tbbaaer_s3ehn79((void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t60 = gm_l1;
            uint8_t t61 = ((t60 == ((uint8_t)39ULL)));
            if (!t61) {
                goto gm_lb11;
            }
            void * t62 = gm_l0;
            gm_b0_1 t63 = gm_f_lex_char_4qk4vjp_s3ehn79((void *)NULL, cx, NULL, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t64 = gm_l1;
            uint8_t t65 = ((t64 == ((uint8_t)59ULL)));
            if (!t65) {
                goto gm_lb12;
            }
            void * t66 = gm_l0;
            void * t67 = gm_l0;
            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
            uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
            if (o70) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 268, 13);
            uint64_t t71 = r69;
            GM_ST(uint64_t, (((uint8_t *)t66) + 24), t71);
            void * t72 = gm_l0;
            gm_t9qkh0rsooc8d t73;
            GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)58ULL));
            uint64_t t74 = gm_l2;
            void * t75 = gm_l0;
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
            gm_t3fcbuehh3bs2 t77;
            GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t77 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 8), t73);
            gm_b0_1 t78 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t72, &t77, t74, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            {
                {
                    uint8_t t79 = gm_l1;
                    uint8_t t80 = ((t79 == ((uint8_t)64ULL)));
                    if (!t80) {
                        goto gm_lb15;
                    }
                    goto gm_lb14;
                }
gm_lb15:;
                {
                    uint8_t t81 = gm_l1;
                    uint8_t t82 = ((t81 == ((uint8_t)35ULL)));
                    if (!t82) {
                        goto gm_lb16;
                    }
                    goto gm_lb14;
                }
gm_lb16:;
                goto gm_lb13;
            }
gm_lb14:;
            void * t83 = gm_l0;
            void * t84 = gm_l0;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)t84) + 24));
            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
            if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 272, 13);
            uint64_t t88 = r86;
            GM_ST(uint64_t, (((uint8_t *)t83) + 24), t88);
            void * t89 = gm_l0;
            gm_tqs5p4n2tq19v t90 = gm_f_peek_72bostn(t89);
            gm_l7 = t90;
            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (t91) {
                uint8_t t92 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                gm_l3 = t92;
            } else {
                gm_l3 = ((uint8_t)0ULL);
            }
            uint8_t t93 = gm_l3;
            uint8_t t94 = gm_f_is_ident_start_rjefpfm(t93);
            if (t94) {
                void * t95 = gm_l0;
                gm_b16_8 t96 = gm_f_scan_ident_h1b2n4u(t95);
                gm_l4 = t96;
                uint8_t t97 = gm_l1;
                uint8_t t98 = ((t97 == ((uint8_t)64ULL)));
                if (t98) {
                    gm_b16_8 t99 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)6ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t99);
                } else {
                    gm_b16_8 t100 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)7ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t100);
                }
                void * t101 = gm_l0;
                uint64_t t102 = gm_l2;
                void * t103 = gm_l0;
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)t103) + 24));
                gm_b0_1 t105 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t101, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l5)), t102, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t106 = gm_l0;
                uint8_t t107 = gm_l1;
                uint8_t t108 = ((t107 == ((uint8_t)64ULL)));
                if (t108) {
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)48ULL));
                    gm_l8 = t109;
                } else {
                    gm_t9qkh0rsooc8d t110;
                    GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)49ULL));
                    gm_l8 = t110;
                }
                gm_t9qkh0rsooc8d t111 = gm_l8;
                uint64_t t112 = gm_l2;
                void * t113 = gm_l0;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                gm_t3fcbuehh3bs2 t115;
                GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t115 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)8ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t115 + 8), t111);
                gm_b0_1 t116 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t106, &t115, t112, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb13:;
        {
            {
                {
                    uint8_t t117 = gm_l1;
                    uint8_t t118 = ((t117 == ((uint8_t)61ULL)));
                    if (!t118) {
                        goto gm_lb19;
                    }
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    uint8_t t119 = gm_l1;
                    uint8_t t120 = ((t119 == ((uint8_t)33ULL)));
                    if (!t120) {
                        goto gm_lb20;
                    }
                    goto gm_lb18;
                }
gm_lb20:;
                goto gm_lb17;
            }
gm_lb18:;
            void * t121 = gm_l0;
            gm_tqs5p4n2tq19v t122 = gm_f_peek_at_74p8lkq(t121, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t123;
            GM_ST(uint8_t, ((uint8_t *)&t123), ((uint8_t)61ULL));
            ((uint8_t *)&t123)[1] = 1;
            uint8_t t124 = (gm_eqb44cb3cf1n(((uint8_t *)&t122), ((uint8_t *)&t123)));
            if (!t124) {
                goto gm_lb17;
            }
            void * t125 = gm_l0;
            uint8_t t126 = gm_l1;
            gm_b0_1 t127 = gm_f_c_equality_u566nc4_s3ehn79((void *)NULL, cx, NULL, t125, t126);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb17:;
        {
            {
                {
                    void * t128 = gm_l0;
                    gm_taari1s0m51a7 t129 = gm_f_scan_punct_ecrh51c(t128);
                    gm_l9 = t129;
                    uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                    if (!t130) {
                        goto gm_lb23;
                    }
                    gm_t9qkh0rsooc8d t131 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
                    gm_l6 = t131;
                    void * t132 = gm_l0;
                    gm_t9qkh0rsooc8d t133 = gm_l6;
                    uint64_t t134 = gm_l2;
                    void * t135 = gm_l0;
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)t135) + 24));
                    gm_t3fcbuehh3bs2 t137;
                    GM_ST(uint8_t, (uint8_t *)&t137 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t137 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t137 + 8), t133);
                    gm_b0_1 t138 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t132, &t137, t134, t136);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb22;
                }
gm_lb23:;
                void * t139 = gm_l0;
                gm_b0_1 t140 = gm_f_unexpected_char_r3t8d4c_s3ehn79((void *)NULL, cx, NULL, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb22:;
            goto gm_lb1;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 260, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_lex_token_h8g44s4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* next */
    gm_b16_8 gm_l4; /* name */
    gm_t3fcbuehh3bs2 gm_l5; /* kind */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 596u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l7;
    gm_t9qkh0rsooc8d gm_l8;
    gm_taari1s0m51a7 gm_l9;
    void * t25 = gm_l0;
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
    gm_l2 = t26;
    {
        {
            {
                {
                    uint8_t t27 = gm_l1;
                    uint8_t t28 = (t27 >= ((uint8_t)97ULL));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    uint8_t t29 = (t27 <= ((uint8_t)122ULL));
                    if (!t29) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t30 = gm_l1;
                    uint8_t t31 = (t30 >= ((uint8_t)65ULL));
                    if (!t31) {
                        goto gm_lb5;
                    }
                    uint8_t t32 = (t30 <= ((uint8_t)90ULL));
                    if (!t32) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t33 = gm_l1;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    if (!t34) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t35 = gm_l0;
            gm_b0_1 t36 = gm_f_lex_word_9li16te_s8bq5vr((void *)NULL, cx, NULL, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t37 = gm_l1;
            uint8_t t38 = (t37 >= ((uint8_t)48ULL));
            if (!t38) {
                goto gm_lb7;
            }
            uint8_t t39 = (t37 <= ((uint8_t)57ULL));
            if (!t39) {
                goto gm_lb7;
            }
            void * t40 = gm_l0;
            gm_b0_1 t41 = gm_f_lex_number_9j9sdfi_s8bq5vr((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t42 = gm_l1;
            uint8_t t43 = ((t42 == ((uint8_t)34ULL)));
            if (!t43) {
                goto gm_lb8;
            }
            void * t44 = gm_l0;
            uint64_t t45 = gm_l2;
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
            gm_b0_1 t47 = gm_f_lex_string_bcdbdjm_s8bq5vr((void *)NULL, cx, NULL, t44, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t48 = gm_l1;
            uint8_t t49 = ((t48 == ((uint8_t)96ULL)));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = gm_l0;
            gm_b0_1 t51 = gm_f_lex_raw_string_uf6bd4g_s8bq5vr((void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t52 = gm_l1;
            uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
            if (!t53) {
                goto gm_lb10;
            }
            void * t54 = gm_l0;
            gm_tqs5p4n2tq19v t55 = gm_f_peek_at_74p8lkq(t54, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t56;
            GM_ST(uint8_t, ((uint8_t *)&t56), ((uint8_t)92ULL));
            ((uint8_t *)&t56)[1] = 1;
            uint8_t t57 = (gm_eqb44cb3cf1n(((uint8_t *)&t55), ((uint8_t *)&t56)));
            if (!t57) {
                goto gm_lb10;
            }
            void * t58 = gm_l0;
            gm_b0_1 t59 = gm_f_lex_line_string_tbbaaer_s8bq5vr((void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t60 = gm_l1;
            uint8_t t61 = ((t60 == ((uint8_t)39ULL)));
            if (!t61) {
                goto gm_lb11;
            }
            void * t62 = gm_l0;
            gm_b0_1 t63 = gm_f_lex_char_4qk4vjp_s8bq5vr((void *)NULL, cx, NULL, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t64 = gm_l1;
            uint8_t t65 = ((t64 == ((uint8_t)59ULL)));
            if (!t65) {
                goto gm_lb12;
            }
            void * t66 = gm_l0;
            void * t67 = gm_l0;
            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
            uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
            if (o70) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 268, 13);
            uint64_t t71 = r69;
            GM_ST(uint64_t, (((uint8_t *)t66) + 24), t71);
            void * t72 = gm_l0;
            gm_t9qkh0rsooc8d t73;
            GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)58ULL));
            uint64_t t74 = gm_l2;
            void * t75 = gm_l0;
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
            gm_t3fcbuehh3bs2 t77;
            GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t77 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 8), t73);
            gm_b0_1 t78 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t72, &t77, t74, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            {
                {
                    uint8_t t79 = gm_l1;
                    uint8_t t80 = ((t79 == ((uint8_t)64ULL)));
                    if (!t80) {
                        goto gm_lb15;
                    }
                    goto gm_lb14;
                }
gm_lb15:;
                {
                    uint8_t t81 = gm_l1;
                    uint8_t t82 = ((t81 == ((uint8_t)35ULL)));
                    if (!t82) {
                        goto gm_lb16;
                    }
                    goto gm_lb14;
                }
gm_lb16:;
                goto gm_lb13;
            }
gm_lb14:;
            void * t83 = gm_l0;
            void * t84 = gm_l0;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)t84) + 24));
            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
            if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 272, 13);
            uint64_t t88 = r86;
            GM_ST(uint64_t, (((uint8_t *)t83) + 24), t88);
            void * t89 = gm_l0;
            gm_tqs5p4n2tq19v t90 = gm_f_peek_72bostn(t89);
            gm_l7 = t90;
            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (t91) {
                uint8_t t92 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                gm_l3 = t92;
            } else {
                gm_l3 = ((uint8_t)0ULL);
            }
            uint8_t t93 = gm_l3;
            uint8_t t94 = gm_f_is_ident_start_rjefpfm(t93);
            if (t94) {
                void * t95 = gm_l0;
                gm_b16_8 t96 = gm_f_scan_ident_h1b2n4u(t95);
                gm_l4 = t96;
                uint8_t t97 = gm_l1;
                uint8_t t98 = ((t97 == ((uint8_t)64ULL)));
                if (t98) {
                    gm_b16_8 t99 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)6ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t99);
                } else {
                    gm_b16_8 t100 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)7ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t100);
                }
                void * t101 = gm_l0;
                uint64_t t102 = gm_l2;
                void * t103 = gm_l0;
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)t103) + 24));
                gm_b0_1 t105 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t101, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l5)), t102, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t106 = gm_l0;
                uint8_t t107 = gm_l1;
                uint8_t t108 = ((t107 == ((uint8_t)64ULL)));
                if (t108) {
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)48ULL));
                    gm_l8 = t109;
                } else {
                    gm_t9qkh0rsooc8d t110;
                    GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)49ULL));
                    gm_l8 = t110;
                }
                gm_t9qkh0rsooc8d t111 = gm_l8;
                uint64_t t112 = gm_l2;
                void * t113 = gm_l0;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                gm_t3fcbuehh3bs2 t115;
                GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t115 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)8ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t115 + 8), t111);
                gm_b0_1 t116 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t106, &t115, t112, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb13:;
        {
            {
                {
                    uint8_t t117 = gm_l1;
                    uint8_t t118 = ((t117 == ((uint8_t)61ULL)));
                    if (!t118) {
                        goto gm_lb19;
                    }
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    uint8_t t119 = gm_l1;
                    uint8_t t120 = ((t119 == ((uint8_t)33ULL)));
                    if (!t120) {
                        goto gm_lb20;
                    }
                    goto gm_lb18;
                }
gm_lb20:;
                goto gm_lb17;
            }
gm_lb18:;
            void * t121 = gm_l0;
            gm_tqs5p4n2tq19v t122 = gm_f_peek_at_74p8lkq(t121, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t123;
            GM_ST(uint8_t, ((uint8_t *)&t123), ((uint8_t)61ULL));
            ((uint8_t *)&t123)[1] = 1;
            uint8_t t124 = (gm_eqb44cb3cf1n(((uint8_t *)&t122), ((uint8_t *)&t123)));
            if (!t124) {
                goto gm_lb17;
            }
            void * t125 = gm_l0;
            uint8_t t126 = gm_l1;
            gm_b0_1 t127 = gm_f_c_equality_u566nc4_s8bq5vr((void *)NULL, cx, NULL, t125, t126);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb17:;
        {
            {
                {
                    void * t128 = gm_l0;
                    gm_taari1s0m51a7 t129 = gm_f_scan_punct_ecrh51c(t128);
                    gm_l9 = t129;
                    uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                    if (!t130) {
                        goto gm_lb23;
                    }
                    gm_t9qkh0rsooc8d t131 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
                    gm_l6 = t131;
                    void * t132 = gm_l0;
                    gm_t9qkh0rsooc8d t133 = gm_l6;
                    uint64_t t134 = gm_l2;
                    void * t135 = gm_l0;
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)t135) + 24));
                    gm_t3fcbuehh3bs2 t137;
                    GM_ST(uint8_t, (uint8_t *)&t137 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t137 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t137 + 8), t133);
                    gm_b0_1 t138 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t132, &t137, t134, t136);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb22;
                }
gm_lb23:;
                void * t139 = gm_l0;
                gm_b0_1 t140 = gm_f_unexpected_char_r3t8d4c_s8bq5vr((void *)NULL, cx, NULL, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb22:;
            goto gm_lb1;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 260, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_token_h8g44s4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_lex_token_h8g44s4 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* lo */
    uint8_t gm_l3; /* next */
    gm_b16_8 gm_l4; /* name */
    gm_t3fcbuehh3bs2 gm_l5; /* kind */
    gm_t9qkh0rsooc8d gm_l6; /* p */
    GM_STACK_CHECK(&F, 596u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l7;
    gm_t9qkh0rsooc8d gm_l8;
    gm_taari1s0m51a7 gm_l9;
    void * t25 = gm_l0;
    uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
    gm_l2 = t26;
    {
        {
            {
                {
                    uint8_t t27 = gm_l1;
                    uint8_t t28 = (t27 >= ((uint8_t)97ULL));
                    if (!t28) {
                        goto gm_lb4;
                    }
                    uint8_t t29 = (t27 <= ((uint8_t)122ULL));
                    if (!t29) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t30 = gm_l1;
                    uint8_t t31 = (t30 >= ((uint8_t)65ULL));
                    if (!t31) {
                        goto gm_lb5;
                    }
                    uint8_t t32 = (t30 <= ((uint8_t)90ULL));
                    if (!t32) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t33 = gm_l1;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    if (!t34) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            void * t35 = gm_l0;
            gm_b0_1 t36 = gm_f_lex_word_9li16te_sso7d0d((void *)NULL, cx, NULL, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t37 = gm_l1;
            uint8_t t38 = (t37 >= ((uint8_t)48ULL));
            if (!t38) {
                goto gm_lb7;
            }
            uint8_t t39 = (t37 <= ((uint8_t)57ULL));
            if (!t39) {
                goto gm_lb7;
            }
            void * t40 = gm_l0;
            gm_b0_1 t41 = gm_f_lex_number_9j9sdfi_sso7d0d((void *)NULL, cx, NULL, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t42 = gm_l1;
            uint8_t t43 = ((t42 == ((uint8_t)34ULL)));
            if (!t43) {
                goto gm_lb8;
            }
            void * t44 = gm_l0;
            uint64_t t45 = gm_l2;
            gm_t9qkh0rsooc8d t46;
            GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)0ULL));
            gm_b0_1 t47 = gm_f_lex_string_bcdbdjm_sso7d0d((void *)NULL, cx, NULL, t44, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t48 = gm_l1;
            uint8_t t49 = ((t48 == ((uint8_t)96ULL)));
            if (!t49) {
                goto gm_lb9;
            }
            void * t50 = gm_l0;
            gm_b0_1 t51 = gm_f_lex_raw_string_uf6bd4g_sso7d0d((void *)NULL, cx, NULL, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t52 = gm_l1;
            uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
            if (!t53) {
                goto gm_lb10;
            }
            void * t54 = gm_l0;
            gm_tqs5p4n2tq19v t55 = gm_f_peek_at_74p8lkq(t54, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t56;
            GM_ST(uint8_t, ((uint8_t *)&t56), ((uint8_t)92ULL));
            ((uint8_t *)&t56)[1] = 1;
            uint8_t t57 = (gm_eqb44cb3cf1n(((uint8_t *)&t55), ((uint8_t *)&t56)));
            if (!t57) {
                goto gm_lb10;
            }
            void * t58 = gm_l0;
            gm_b0_1 t59 = gm_f_lex_line_string_tbbaaer_sso7d0d((void *)NULL, cx, NULL, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t60 = gm_l1;
            uint8_t t61 = ((t60 == ((uint8_t)39ULL)));
            if (!t61) {
                goto gm_lb11;
            }
            void * t62 = gm_l0;
            gm_b0_1 t63 = gm_f_lex_char_4qk4vjp_sso7d0d((void *)NULL, cx, NULL, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t64 = gm_l1;
            uint8_t t65 = ((t64 == ((uint8_t)59ULL)));
            if (!t65) {
                goto gm_lb12;
            }
            void * t66 = gm_l0;
            void * t67 = gm_l0;
            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)t67) + 24));
            uint64_t r69; bool o70 = __builtin_add_overflow(t68, ((uint64_t)1ULL), &r69);
            if (o70) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 268, 13);
            uint64_t t71 = r69;
            GM_ST(uint64_t, (((uint8_t *)t66) + 24), t71);
            void * t72 = gm_l0;
            gm_t9qkh0rsooc8d t73;
            GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)58ULL));
            uint64_t t74 = gm_l2;
            void * t75 = gm_l0;
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
            gm_t3fcbuehh3bs2 t77;
            GM_ST(uint8_t, (uint8_t *)&t77 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t77 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t77 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t77 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t77 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t77 + 8), t73);
            gm_b0_1 t78 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t72, &t77, t74, t76);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb12:;
        {
            {
                {
                    uint8_t t79 = gm_l1;
                    uint8_t t80 = ((t79 == ((uint8_t)64ULL)));
                    if (!t80) {
                        goto gm_lb15;
                    }
                    goto gm_lb14;
                }
gm_lb15:;
                {
                    uint8_t t81 = gm_l1;
                    uint8_t t82 = ((t81 == ((uint8_t)35ULL)));
                    if (!t82) {
                        goto gm_lb16;
                    }
                    goto gm_lb14;
                }
gm_lb16:;
                goto gm_lb13;
            }
gm_lb14:;
            void * t83 = gm_l0;
            void * t84 = gm_l0;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)t84) + 24));
            uint64_t r86; bool o87 = __builtin_add_overflow(t85, ((uint64_t)1ULL), &r86);
            if (o87) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 272, 13);
            uint64_t t88 = r86;
            GM_ST(uint64_t, (((uint8_t *)t83) + 24), t88);
            void * t89 = gm_l0;
            gm_tqs5p4n2tq19v t90 = gm_f_peek_72bostn(t89);
            gm_l7 = t90;
            uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
            if (t91) {
                uint8_t t92 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                gm_l3 = t92;
            } else {
                gm_l3 = ((uint8_t)0ULL);
            }
            uint8_t t93 = gm_l3;
            uint8_t t94 = gm_f_is_ident_start_rjefpfm(t93);
            if (t94) {
                void * t95 = gm_l0;
                gm_b16_8 t96 = gm_f_scan_ident_h1b2n4u(t95);
                gm_l4 = t96;
                uint8_t t97 = gm_l1;
                uint8_t t98 = ((t97 == ((uint8_t)64ULL)));
                if (t98) {
                    gm_b16_8 t99 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)6ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t99);
                } else {
                    gm_b16_8 t100 = gm_l4;
                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l5 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&gm_l5 + 0), ((uint8_t)7ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 8), t100);
                }
                void * t101 = gm_l0;
                uint64_t t102 = gm_l2;
                void * t103 = gm_l0;
                uint64_t t104 = GM_LD(uint64_t, (((uint8_t *)t103) + 24));
                gm_b0_1 t105 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t101, &(*(gm_t3fcbuehh3bs2 *)((uint8_t *)&gm_l5)), t102, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t106 = gm_l0;
                uint8_t t107 = gm_l1;
                uint8_t t108 = ((t107 == ((uint8_t)64ULL)));
                if (t108) {
                    gm_t9qkh0rsooc8d t109;
                    GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)48ULL));
                    gm_l8 = t109;
                } else {
                    gm_t9qkh0rsooc8d t110;
                    GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)49ULL));
                    gm_l8 = t110;
                }
                gm_t9qkh0rsooc8d t111 = gm_l8;
                uint64_t t112 = gm_l2;
                void * t113 = gm_l0;
                uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                gm_t3fcbuehh3bs2 t115;
                GM_ST(uint8_t, (uint8_t *)&t115 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t115 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t115 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t115 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t115 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)8ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t115 + 8), t111);
                gm_b0_1 t116 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t106, &t115, t112, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb13:;
        {
            {
                {
                    uint8_t t117 = gm_l1;
                    uint8_t t118 = ((t117 == ((uint8_t)61ULL)));
                    if (!t118) {
                        goto gm_lb19;
                    }
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    uint8_t t119 = gm_l1;
                    uint8_t t120 = ((t119 == ((uint8_t)33ULL)));
                    if (!t120) {
                        goto gm_lb20;
                    }
                    goto gm_lb18;
                }
gm_lb20:;
                goto gm_lb17;
            }
gm_lb18:;
            void * t121 = gm_l0;
            gm_tqs5p4n2tq19v t122 = gm_f_peek_at_74p8lkq(t121, ((uint64_t)1ULL));
            gm_tqs5p4n2tq19v t123;
            GM_ST(uint8_t, ((uint8_t *)&t123), ((uint8_t)61ULL));
            ((uint8_t *)&t123)[1] = 1;
            uint8_t t124 = (gm_eqb44cb3cf1n(((uint8_t *)&t122), ((uint8_t *)&t123)));
            if (!t124) {
                goto gm_lb17;
            }
            void * t125 = gm_l0;
            uint8_t t126 = gm_l1;
            gm_b0_1 t127 = gm_f_c_equality_u566nc4_sso7d0d((void *)NULL, cx, NULL, t125, t126);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb17:;
        {
            {
                {
                    void * t128 = gm_l0;
                    gm_taari1s0m51a7 t129 = gm_f_scan_punct_ecrh51c(t128);
                    gm_l9 = t129;
                    uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                    if (!t130) {
                        goto gm_lb23;
                    }
                    gm_t9qkh0rsooc8d t131 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
                    gm_l6 = t131;
                    void * t132 = gm_l0;
                    gm_t9qkh0rsooc8d t133 = gm_l6;
                    uint64_t t134 = gm_l2;
                    void * t135 = gm_l0;
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)t135) + 24));
                    gm_t3fcbuehh3bs2 t137;
                    GM_ST(uint8_t, (uint8_t *)&t137 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t137 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t137 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t137 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t137 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t137 + 8), t133);
                    gm_b0_1 t138 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t132, &t137, t134, t136);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb22;
                }
gm_lb23:;
                void * t139 = gm_l0;
                gm_b0_1 t140 = gm_f_unexpected_char_r3t8d4c_sso7d0d((void *)NULL, cx, NULL, t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb22:;
            goto gm_lb1;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 260, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_word_9li16te F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_b16_8 gm_l2; /* text */
    gm_t9qkh0rsooc8d gm_l3; /* kw */
    gm_taari1s0m51a7 gm_l4; /* two_word */
    uint64_t gm_l5; /* end */
    uint64_t gm_l6; /* e */
    uint64_t gm_l7; /* e */
    gm_t9qkh0rsooc8d gm_l8; /* p */
    GM_STACK_CHECK(&F, 675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 24));
    gm_l1 = t11;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_f_scan_ident_h1b2n4u(t12);
    gm_l2 = t13;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t15 = ((t14 == ((uint64_t)1ULL)));
    if (t15) {
        {
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_srcvmmksi0829pa, 334, 12);
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t19 = ((t18 == ((uint8_t)99ULL)));
                if (!t19) {
                    goto gm_lb2;
                }
                void * t20 = gm_l0;
                gm_tqs5p4n2tq19v t21 = gm_f_peek_72bostn(t20);
                gm_tqs5p4n2tq19v t22;
                GM_ST(uint8_t, ((uint8_t *)&t22), ((uint8_t)34ULL));
                ((uint8_t *)&t22)[1] = 1;
                uint8_t t23 = (gm_eqb44cb3cf1n(((uint8_t *)&t21), ((uint8_t *)&t22)));
                if (!t23) {
                    goto gm_lb2;
                }
                void * t24 = gm_l0;
                uint64_t t25 = gm_l1;
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                gm_b0_1 t27 = gm_f_lex_string_bcdbdjm((void *)NULL, cx, NULL, t24, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t29, gm_srcvmmksi0829pa, 338, 12);
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t31 = ((t30 == ((uint8_t)95ULL)));
        if (t31) {
            void * t32 = gm_l0;
            uint64_t t33 = gm_l1;
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t34) + 24));
            gm_t3fcbuehh3bs2 t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
            gm_b0_1 t37 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t32, &t36, t33, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    gm_b16_8 t38 = gm_l2;
    gm_taari1s0m51a7 t39 = gm_f_keyword_from_1ofmh1u(t38);
    gm_l9 = t39;
    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
    if (t40) {
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
        gm_l3 = t41;
    } else {
        void * t42 = gm_l0;
        gm_b16_8 t43 = gm_l2;
        uint64_t t44 = gm_l1;
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
        gm_t3fcbuehh3bs2 t47;
        GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t43);
        gm_b0_1 t48 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t42, &t47, t44, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_taari1s0m51a7 t49;
    memset(&t49, 0, sizeof t49);
    gm_l4 = t49;
    gm_l5 = ((uint64_t)0ULL);
    gm_t9qkh0rsooc8d t50 = gm_l3;
    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
    uint8_t t52 = (uint8_t)((t51 == ((uint8_t)16ULL)));
    gm_t9qkh0rsooc8d t53;
    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)16ULL));
    if (t52) {
        {
            {
                void * t54 = gm_l0;
                void * t55 = gm_l0;
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_scvhpklutvpjg));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(3));
                gm_tf5srh4mp4b3i t58 = gm_f_second_word_end_dpnj7g8(t54, t56, t57);
                gm_l10 = t58;
                uint8_t t59 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                if (!t59) {
                    goto gm_lb4;
                }
                uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                gm_l6 = t60;
                gm_t9qkh0rsooc8d t61;
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)68ULL));
                gm_taari1s0m51a7 t62;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62), t61);
                ((uint8_t *)&t62)[1] = 1;
                gm_l4 = t62;
                uint64_t t63 = gm_l6;
                gm_l5 = t63;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    } else {
        gm_t9qkh0rsooc8d t64 = gm_l3;
        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&t64) + 0));
        uint8_t t66 = (uint8_t)((t65 == ((uint8_t)18ULL)));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)18ULL));
        if (t66) {
            {
                {
                    void * t68 = gm_l0;
                    void * t69 = gm_l0;
                    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
                    gm_b16_8 t71;
                    GM_ST(void *, (uint8_t *)&t71, (void *)(gm_svbhcvlahd4n2));
                    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(2));
                    gm_tf5srh4mp4b3i t72 = gm_f_second_word_end_dpnj7g8(t68, t70, t71);
                    gm_l11 = t72;
                    uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (!t73) {
                        goto gm_lb6;
                    }
                    uint64_t t74 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                    gm_l7 = t74;
                    gm_t9qkh0rsooc8d t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)69ULL));
                    gm_taari1s0m51a7 t76;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76), t75);
                    ((uint8_t *)&t76)[1] = 1;
                    gm_l4 = t76;
                    uint64_t t77 = gm_l7;
                    gm_l5 = t77;
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
        }
    }
    {
        {
            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
            if (!t78) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
            gm_l8 = t79;
            void * t80 = gm_l0;
            uint64_t t81 = gm_l5;
            GM_ST(uint64_t, (((uint8_t *)t80) + 24), t81);
            void * t82 = gm_l0;
            gm_t9qkh0rsooc8d t83 = gm_l8;
            uint64_t t84 = gm_l1;
            uint64_t t85 = gm_l5;
            gm_t3fcbuehh3bs2 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t86 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t86 + 8), t83);
            gm_b0_1 t87 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t82, &t86, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb7;
        }
gm_lb8:;
        void * t88 = gm_l0;
        gm_t9qkh0rsooc8d t89 = gm_l3;
        uint64_t t90 = gm_l1;
        void * t91 = gm_l0;
        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)t91) + 24));
        gm_t3fcbuehh3bs2 t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t93 + 8), t89);
        gm_b0_1 t94 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t88, &t93, t90, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
gm_lb7:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_word_9li16te F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_b16_8 gm_l2; /* text */
    gm_t9qkh0rsooc8d gm_l3; /* kw */
    gm_taari1s0m51a7 gm_l4; /* two_word */
    uint64_t gm_l5; /* end */
    uint64_t gm_l6; /* e */
    uint64_t gm_l7; /* e */
    gm_t9qkh0rsooc8d gm_l8; /* p */
    GM_STACK_CHECK(&F, 675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 24));
    gm_l1 = t11;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_f_scan_ident_h1b2n4u(t12);
    gm_l2 = t13;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t15 = ((t14 == ((uint64_t)1ULL)));
    if (t15) {
        {
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_srcvmmksi0829pa, 334, 12);
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t19 = ((t18 == ((uint8_t)99ULL)));
                if (!t19) {
                    goto gm_lb2;
                }
                void * t20 = gm_l0;
                gm_tqs5p4n2tq19v t21 = gm_f_peek_72bostn(t20);
                gm_tqs5p4n2tq19v t22;
                GM_ST(uint8_t, ((uint8_t *)&t22), ((uint8_t)34ULL));
                ((uint8_t *)&t22)[1] = 1;
                uint8_t t23 = (gm_eqb44cb3cf1n(((uint8_t *)&t21), ((uint8_t *)&t22)));
                if (!t23) {
                    goto gm_lb2;
                }
                void * t24 = gm_l0;
                uint64_t t25 = gm_l1;
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                gm_b0_1 t27 = gm_f_lex_string_bcdbdjm_s3ehn79((void *)NULL, cx, NULL, t24, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t29, gm_srcvmmksi0829pa, 338, 12);
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t31 = ((t30 == ((uint8_t)95ULL)));
        if (t31) {
            void * t32 = gm_l0;
            uint64_t t33 = gm_l1;
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t34) + 24));
            gm_t3fcbuehh3bs2 t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
            gm_b0_1 t37 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t32, &t36, t33, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    gm_b16_8 t38 = gm_l2;
    gm_taari1s0m51a7 t39 = gm_f_keyword_from_1ofmh1u(t38);
    gm_l9 = t39;
    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
    if (t40) {
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
        gm_l3 = t41;
    } else {
        void * t42 = gm_l0;
        gm_b16_8 t43 = gm_l2;
        uint64_t t44 = gm_l1;
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
        gm_t3fcbuehh3bs2 t47;
        GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t43);
        gm_b0_1 t48 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t42, &t47, t44, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_taari1s0m51a7 t49;
    memset(&t49, 0, sizeof t49);
    gm_l4 = t49;
    gm_l5 = ((uint64_t)0ULL);
    gm_t9qkh0rsooc8d t50 = gm_l3;
    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
    uint8_t t52 = (uint8_t)((t51 == ((uint8_t)16ULL)));
    gm_t9qkh0rsooc8d t53;
    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)16ULL));
    if (t52) {
        {
            {
                void * t54 = gm_l0;
                void * t55 = gm_l0;
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_scvhpklutvpjg));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(3));
                gm_tf5srh4mp4b3i t58 = gm_f_second_word_end_dpnj7g8(t54, t56, t57);
                gm_l10 = t58;
                uint8_t t59 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                if (!t59) {
                    goto gm_lb4;
                }
                uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                gm_l6 = t60;
                gm_t9qkh0rsooc8d t61;
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)68ULL));
                gm_taari1s0m51a7 t62;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62), t61);
                ((uint8_t *)&t62)[1] = 1;
                gm_l4 = t62;
                uint64_t t63 = gm_l6;
                gm_l5 = t63;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    } else {
        gm_t9qkh0rsooc8d t64 = gm_l3;
        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&t64) + 0));
        uint8_t t66 = (uint8_t)((t65 == ((uint8_t)18ULL)));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)18ULL));
        if (t66) {
            {
                {
                    void * t68 = gm_l0;
                    void * t69 = gm_l0;
                    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
                    gm_b16_8 t71;
                    GM_ST(void *, (uint8_t *)&t71, (void *)(gm_svbhcvlahd4n2));
                    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(2));
                    gm_tf5srh4mp4b3i t72 = gm_f_second_word_end_dpnj7g8(t68, t70, t71);
                    gm_l11 = t72;
                    uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (!t73) {
                        goto gm_lb6;
                    }
                    uint64_t t74 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                    gm_l7 = t74;
                    gm_t9qkh0rsooc8d t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)69ULL));
                    gm_taari1s0m51a7 t76;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76), t75);
                    ((uint8_t *)&t76)[1] = 1;
                    gm_l4 = t76;
                    uint64_t t77 = gm_l7;
                    gm_l5 = t77;
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
        }
    }
    {
        {
            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
            if (!t78) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
            gm_l8 = t79;
            void * t80 = gm_l0;
            uint64_t t81 = gm_l5;
            GM_ST(uint64_t, (((uint8_t *)t80) + 24), t81);
            void * t82 = gm_l0;
            gm_t9qkh0rsooc8d t83 = gm_l8;
            uint64_t t84 = gm_l1;
            uint64_t t85 = gm_l5;
            gm_t3fcbuehh3bs2 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t86 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t86 + 8), t83);
            gm_b0_1 t87 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t82, &t86, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb7;
        }
gm_lb8:;
        void * t88 = gm_l0;
        gm_t9qkh0rsooc8d t89 = gm_l3;
        uint64_t t90 = gm_l1;
        void * t91 = gm_l0;
        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)t91) + 24));
        gm_t3fcbuehh3bs2 t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t93 + 8), t89);
        gm_b0_1 t94 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t88, &t93, t90, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
gm_lb7:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_word_9li16te F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_b16_8 gm_l2; /* text */
    gm_t9qkh0rsooc8d gm_l3; /* kw */
    gm_taari1s0m51a7 gm_l4; /* two_word */
    uint64_t gm_l5; /* end */
    uint64_t gm_l6; /* e */
    uint64_t gm_l7; /* e */
    gm_t9qkh0rsooc8d gm_l8; /* p */
    GM_STACK_CHECK(&F, 675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 24));
    gm_l1 = t11;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_f_scan_ident_h1b2n4u(t12);
    gm_l2 = t13;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t15 = ((t14 == ((uint64_t)1ULL)));
    if (t15) {
        {
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_srcvmmksi0829pa, 334, 12);
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t19 = ((t18 == ((uint8_t)99ULL)));
                if (!t19) {
                    goto gm_lb2;
                }
                void * t20 = gm_l0;
                gm_tqs5p4n2tq19v t21 = gm_f_peek_72bostn(t20);
                gm_tqs5p4n2tq19v t22;
                GM_ST(uint8_t, ((uint8_t *)&t22), ((uint8_t)34ULL));
                ((uint8_t *)&t22)[1] = 1;
                uint8_t t23 = (gm_eqb44cb3cf1n(((uint8_t *)&t21), ((uint8_t *)&t22)));
                if (!t23) {
                    goto gm_lb2;
                }
                void * t24 = gm_l0;
                uint64_t t25 = gm_l1;
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                gm_b0_1 t27 = gm_f_lex_string_bcdbdjm_s8bq5vr((void *)NULL, cx, NULL, t24, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t29, gm_srcvmmksi0829pa, 338, 12);
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t31 = ((t30 == ((uint8_t)95ULL)));
        if (t31) {
            void * t32 = gm_l0;
            uint64_t t33 = gm_l1;
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t34) + 24));
            gm_t3fcbuehh3bs2 t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
            gm_b0_1 t37 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t32, &t36, t33, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    gm_b16_8 t38 = gm_l2;
    gm_taari1s0m51a7 t39 = gm_f_keyword_from_1ofmh1u(t38);
    gm_l9 = t39;
    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
    if (t40) {
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
        gm_l3 = t41;
    } else {
        void * t42 = gm_l0;
        gm_b16_8 t43 = gm_l2;
        uint64_t t44 = gm_l1;
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
        gm_t3fcbuehh3bs2 t47;
        GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t43);
        gm_b0_1 t48 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t42, &t47, t44, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_taari1s0m51a7 t49;
    memset(&t49, 0, sizeof t49);
    gm_l4 = t49;
    gm_l5 = ((uint64_t)0ULL);
    gm_t9qkh0rsooc8d t50 = gm_l3;
    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
    uint8_t t52 = (uint8_t)((t51 == ((uint8_t)16ULL)));
    gm_t9qkh0rsooc8d t53;
    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)16ULL));
    if (t52) {
        {
            {
                void * t54 = gm_l0;
                void * t55 = gm_l0;
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_scvhpklutvpjg));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(3));
                gm_tf5srh4mp4b3i t58 = gm_f_second_word_end_dpnj7g8(t54, t56, t57);
                gm_l10 = t58;
                uint8_t t59 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                if (!t59) {
                    goto gm_lb4;
                }
                uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                gm_l6 = t60;
                gm_t9qkh0rsooc8d t61;
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)68ULL));
                gm_taari1s0m51a7 t62;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62), t61);
                ((uint8_t *)&t62)[1] = 1;
                gm_l4 = t62;
                uint64_t t63 = gm_l6;
                gm_l5 = t63;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    } else {
        gm_t9qkh0rsooc8d t64 = gm_l3;
        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&t64) + 0));
        uint8_t t66 = (uint8_t)((t65 == ((uint8_t)18ULL)));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)18ULL));
        if (t66) {
            {
                {
                    void * t68 = gm_l0;
                    void * t69 = gm_l0;
                    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
                    gm_b16_8 t71;
                    GM_ST(void *, (uint8_t *)&t71, (void *)(gm_svbhcvlahd4n2));
                    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(2));
                    gm_tf5srh4mp4b3i t72 = gm_f_second_word_end_dpnj7g8(t68, t70, t71);
                    gm_l11 = t72;
                    uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (!t73) {
                        goto gm_lb6;
                    }
                    uint64_t t74 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                    gm_l7 = t74;
                    gm_t9qkh0rsooc8d t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)69ULL));
                    gm_taari1s0m51a7 t76;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76), t75);
                    ((uint8_t *)&t76)[1] = 1;
                    gm_l4 = t76;
                    uint64_t t77 = gm_l7;
                    gm_l5 = t77;
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
        }
    }
    {
        {
            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
            if (!t78) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
            gm_l8 = t79;
            void * t80 = gm_l0;
            uint64_t t81 = gm_l5;
            GM_ST(uint64_t, (((uint8_t *)t80) + 24), t81);
            void * t82 = gm_l0;
            gm_t9qkh0rsooc8d t83 = gm_l8;
            uint64_t t84 = gm_l1;
            uint64_t t85 = gm_l5;
            gm_t3fcbuehh3bs2 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t86 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t86 + 8), t83);
            gm_b0_1 t87 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t82, &t86, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb7;
        }
gm_lb8:;
        void * t88 = gm_l0;
        gm_t9qkh0rsooc8d t89 = gm_l3;
        uint64_t t90 = gm_l1;
        void * t91 = gm_l0;
        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)t91) + 24));
        gm_t3fcbuehh3bs2 t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t93 + 8), t89);
        gm_b0_1 t94 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t88, &t93, t90, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
gm_lb7:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_word_9li16te_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_word_9li16te F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_b16_8 gm_l2; /* text */
    gm_t9qkh0rsooc8d gm_l3; /* kw */
    gm_taari1s0m51a7 gm_l4; /* two_word */
    uint64_t gm_l5; /* end */
    uint64_t gm_l6; /* e */
    uint64_t gm_l7; /* e */
    gm_t9qkh0rsooc8d gm_l8; /* p */
    GM_STACK_CHECK(&F, 675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    void * t10 = gm_l0;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)t10) + 24));
    gm_l1 = t11;
    void * t12 = gm_l0;
    gm_b16_8 t13 = gm_f_scan_ident_h1b2n4u(t12);
    gm_l2 = t13;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t15 = ((t14 == ((uint64_t)1ULL)));
    if (t15) {
        {
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_srcvmmksi0829pa, 334, 12);
                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t19 = ((t18 == ((uint8_t)99ULL)));
                if (!t19) {
                    goto gm_lb2;
                }
                void * t20 = gm_l0;
                gm_tqs5p4n2tq19v t21 = gm_f_peek_72bostn(t20);
                gm_tqs5p4n2tq19v t22;
                GM_ST(uint8_t, ((uint8_t *)&t22), ((uint8_t)34ULL));
                ((uint8_t *)&t22)[1] = 1;
                uint8_t t23 = (gm_eqb44cb3cf1n(((uint8_t *)&t21), ((uint8_t *)&t22)));
                if (!t23) {
                    goto gm_lb2;
                }
                void * t24 = gm_l0;
                uint64_t t25 = gm_l1;
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                gm_b0_1 t27 = gm_f_lex_string_bcdbdjm_sso7d0d((void *)NULL, cx, NULL, t24, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        void * t28 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t29, gm_srcvmmksi0829pa, 338, 12);
        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)0ULL) * 1));
        uint8_t t31 = ((t30 == ((uint8_t)95ULL)));
        if (t31) {
            void * t32 = gm_l0;
            uint64_t t33 = gm_l1;
            void * t34 = gm_l0;
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)t34) + 24));
            gm_t3fcbuehh3bs2 t36;
            GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t36 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
            gm_b0_1 t37 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t32, &t36, t33, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    gm_b16_8 t38 = gm_l2;
    gm_taari1s0m51a7 t39 = gm_f_keyword_from_1ofmh1u(t38);
    gm_l9 = t39;
    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
    if (t40) {
        gm_t9qkh0rsooc8d t41 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l9));
        gm_l3 = t41;
    } else {
        void * t42 = gm_l0;
        gm_b16_8 t43 = gm_l2;
        uint64_t t44 = gm_l1;
        void * t45 = gm_l0;
        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
        gm_t3fcbuehh3bs2 t47;
        GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)0ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 8), t43);
        gm_b0_1 t48 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t42, &t47, t44, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    gm_taari1s0m51a7 t49;
    memset(&t49, 0, sizeof t49);
    gm_l4 = t49;
    gm_l5 = ((uint64_t)0ULL);
    gm_t9qkh0rsooc8d t50 = gm_l3;
    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&t50) + 0));
    uint8_t t52 = (uint8_t)((t51 == ((uint8_t)16ULL)));
    gm_t9qkh0rsooc8d t53;
    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)16ULL));
    if (t52) {
        {
            {
                void * t54 = gm_l0;
                void * t55 = gm_l0;
                uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                gm_b16_8 t57;
                GM_ST(void *, (uint8_t *)&t57, (void *)(gm_scvhpklutvpjg));
                GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(3));
                gm_tf5srh4mp4b3i t58 = gm_f_second_word_end_dpnj7g8(t54, t56, t57);
                gm_l10 = t58;
                uint8_t t59 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
                if (!t59) {
                    goto gm_lb4;
                }
                uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l10));
                gm_l6 = t60;
                gm_t9qkh0rsooc8d t61;
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)68ULL));
                gm_taari1s0m51a7 t62;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62), t61);
                ((uint8_t *)&t62)[1] = 1;
                gm_l4 = t62;
                uint64_t t63 = gm_l6;
                gm_l5 = t63;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    } else {
        gm_t9qkh0rsooc8d t64 = gm_l3;
        uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&t64) + 0));
        uint8_t t66 = (uint8_t)((t65 == ((uint8_t)18ULL)));
        gm_t9qkh0rsooc8d t67;
        GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)18ULL));
        if (t66) {
            {
                {
                    void * t68 = gm_l0;
                    void * t69 = gm_l0;
                    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
                    gm_b16_8 t71;
                    GM_ST(void *, (uint8_t *)&t71, (void *)(gm_svbhcvlahd4n2));
                    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(2));
                    gm_tf5srh4mp4b3i t72 = gm_f_second_word_end_dpnj7g8(t68, t70, t71);
                    gm_l11 = t72;
                    uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (!t73) {
                        goto gm_lb6;
                    }
                    uint64_t t74 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                    gm_l7 = t74;
                    gm_t9qkh0rsooc8d t75;
                    GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)69ULL));
                    gm_taari1s0m51a7 t76;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76), t75);
                    ((uint8_t *)&t76)[1] = 1;
                    gm_l4 = t76;
                    uint64_t t77 = gm_l7;
                    gm_l5 = t77;
                    goto gm_lb5;
                }
gm_lb6:;
            }
gm_lb5:;
        }
    }
    {
        {
            uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l4))[1] != 0);
            if (!t78) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l4));
            gm_l8 = t79;
            void * t80 = gm_l0;
            uint64_t t81 = gm_l5;
            GM_ST(uint64_t, (((uint8_t *)t80) + 24), t81);
            void * t82 = gm_l0;
            gm_t9qkh0rsooc8d t83 = gm_l8;
            uint64_t t84 = gm_l1;
            uint64_t t85 = gm_l5;
            gm_t3fcbuehh3bs2 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t86 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t86 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t86 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t86 + 8), t83);
            gm_b0_1 t87 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t82, &t86, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb7;
        }
gm_lb8:;
        void * t88 = gm_l0;
        gm_t9qkh0rsooc8d t89 = gm_l3;
        uint64_t t90 = gm_l1;
        void * t91 = gm_l0;
        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)t91) + 24));
        gm_t3fcbuehh3bs2 t93;
        GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t93 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t93 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t93 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t93 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t93 + 8), t89);
        gm_b0_1 t94 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t88, &t93, t90, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
gm_lb7:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_line_comment_s71u8hq F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* is_doc */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* text */
    uint64_t gm_l6; /* next */
    GM_STACK_CHECK(&F, 669u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 24));
    gm_l1 = t9;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_at_74p8lkq(t10, ((uint64_t)2ULL));
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)47ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        gm_tqs5p4n2tq19v t15 = gm_f_peek_at_74p8lkq(t14, ((uint64_t)3ULL));
        gm_tqs5p4n2tq19v t16;
        GM_ST(uint8_t, ((uint8_t *)&t16), ((uint8_t)47ULL));
        ((uint8_t *)&t16)[1] = 1;
        uint8_t t17 = (!gm_eqb44cb3cf1n(((uint8_t *)&t15), ((uint8_t *)&t16)));
        gm_l7 = t17;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t18 = gm_l7;
    gm_l2 = t18;
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)2ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 177, 10);
    uint64_t t22 = r20;
    gm_l3 = t22;
    {
        for (;;) {
            void * t23 = gm_l0;
            uint64_t t24 = gm_l3;
            gm_tqs5p4n2tq19v t25 = gm_f_byte_b4v8vul(t23, t24);
            gm_l8 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
            if (!t26) {
                goto gm_lb1;
            }
            uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
            gm_l4 = t27;
            {
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                if (t29) {
                    goto gm_lb1;
                }
                uint8_t t30 = gm_l4;
                uint8_t t31 = ((t30 == ((uint8_t)13ULL)));
                if (t31) {
                    void * t32 = gm_l0;
                    uint64_t t33 = gm_l3;
                    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                    if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 181, 24);
                    uint64_t t36 = r34;
                    gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                    gm_tqs5p4n2tq19v t38;
                    GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)10ULL));
                    ((uint8_t *)&t38)[1] = 1;
                    uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                    if (t39) {
                        goto gm_lb1;
                    }
                    void * t40 = gm_l0;
                    uint64_t t41 = gm_l3;
                    uint64_t t42 = gm_l3;
                    uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                    if (o44) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 182, 25);
                    uint64_t t45 = r43;
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                    gm_b0_1 t47 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t40, t41, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t48 = gm_l3;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                if (o50) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 184, 9);
                uint64_t t51 = r49;
                gm_l3 = t51;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t52 = gm_l2;
    if (t52) {
        void * t53 = gm_l0;
        void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 8) + 8));
        uint64_t t56 = gm_l1;
        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)3ULL), &r57);
        if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 187, 24);
        uint64_t t59 = r57;
        uint64_t t60 = gm_l3;
        uint64_t t61 = (uintptr_t)t59;
        uint64_t t62 = (uintptr_t)t60;
        if (t61 > t62 || t62 > (uintptr_t)t55) gm_trap_slice(t61, t62, t55, gm_srcvmmksi0829pa, 187, 17);
        uint64_t t63 = ((uintptr_t)t60) - (uintptr_t)t59;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(((uint8_t *)t54 + (uintptr_t)t59 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(t63));
        gm_l5 = t64;
        gm_b16_8 t65 = gm_l5;
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s3p0rbs9hc3lg));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
        uint8_t t67 = gm_f_starts_with_6vvt01e(t65, t66);
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t70 = (uintptr_t)((uint64_t)1ULL);
            uint64_t t71 = (uintptr_t)t69;
            if (t70 > t71 || t71 > (uintptr_t)t69) gm_trap_slice(t70, t71, t69, gm_srcvmmksi0829pa, 188, 43);
            uint64_t t72 = ((uintptr_t)t69) - (uintptr_t)((uint64_t)1ULL);
            gm_b16_8 t73;
            GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t68 + (uintptr_t)((uint64_t)1ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
            gm_l5 = t73;
        }
        uint64_t t74 = gm_l3;
        gm_l6 = t74;
        void * t75 = gm_l0;
        uint64_t t76 = gm_l6;
        gm_tqs5p4n2tq19v t77 = gm_f_byte_b4v8vul(t75, t76);
        gm_tqs5p4n2tq19v t78;
        GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)13ULL));
        ((uint8_t *)&t78)[1] = 1;
        uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
        if (t79) {
            uint64_t t80 = gm_l6;
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 190, 36);
            uint64_t t83 = r81;
            gm_l6 = t83;
        }
        void * t84 = gm_l0;
        uint64_t t85 = gm_l6;
        gm_tqs5p4n2tq19v t86 = gm_f_byte_b4v8vul(t84, t85);
        gm_tqs5p4n2tq19v t87;
        GM_ST(uint8_t, ((uint8_t *)&t87), ((uint8_t)10ULL));
        ((uint8_t *)&t87)[1] = 1;
        uint8_t t88 = (gm_eqb44cb3cf1n(((uint8_t *)&t86), ((uint8_t *)&t87)));
        if (t88) {
            uint64_t t89 = gm_l6;
            uint64_t r90; bool o91 = __builtin_add_overflow(t89, ((uint64_t)1ULL), &r90);
            if (o91) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 192, 13);
            uint64_t t92 = r90;
            gm_l6 = t92;
            {
                for (;;) {
                    void * t93 = gm_l0;
                    uint64_t t94 = gm_l6;
                    gm_tqs5p4n2tq19v t95 = gm_f_byte_b4v8vul(t93, t94);
                    gm_tqs5p4n2tq19v t96;
                    GM_ST(uint8_t, ((uint8_t *)&t96), ((uint8_t)32ULL));
                    ((uint8_t *)&t96)[1] = 1;
                    gm_tqs5p4n2tq19v t97;
                    GM_ST(uint8_t, ((uint8_t *)&t97), ((uint8_t)9ULL));
                    ((uint8_t *)&t97)[1] = 1;
                    gm_t5r6k0fdcfsb3 t98;
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 0), t96);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 2), t97);
                    uint8_t t99 = 0;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 0, ((uint8_t *)&t95))) t99 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 2, ((uint8_t *)&t95))) t99 = 1;
                    uint8_t t100 = (uint8_t)(t99);
                    if (!t100) {
                        goto gm_lb4;
                    }
                    {
                        uint64_t t101 = gm_l6;
                        uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                        if (o103) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 193, 50);
                        uint64_t t104 = r102;
                        gm_l6 = t104;
                    }
gm_lb6:;
                }
            }
gm_lb4:;
        }
        void * t105 = gm_l0;
        void * t106 = (void *)(((uint8_t *)t105) + 80);
        void * t107 = gm_l0;
        uint64_t t108 = gm_l1;
        uint64_t t109 = gm_l3;
        gm_tl874t2atnlh3 t110 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t107, t108, t109));
        gm_b16_8 t111 = gm_l5;
        uint64_t t112 = gm_l6;
        if (!((uint64_t)(t112) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 195, 76);
        uint32_t t113 = (uint32_t)t112;
        gm_t3jim1gvsdr87 t114;
        GM_ST(uint32_t, (uint8_t *)&t114 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t114 + 36, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t114 + 0), t110);
        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 16), t111);
        GM_ST(uint32_t, ((uint8_t *)&t114 + 32), t113);
        gm_b0_1 t115 = gm_f_push_o6f0em6((void *)NULL, cx, NULL, t106, &t114);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t116 = gm_l0;
    uint64_t t117 = gm_l3;
    GM_ST(uint64_t, (((uint8_t *)t116) + 24), t117);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_line_comment_s71u8hq F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* is_doc */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* text */
    uint64_t gm_l6; /* next */
    GM_STACK_CHECK(&F, 669u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 24));
    gm_l1 = t9;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_at_74p8lkq(t10, ((uint64_t)2ULL));
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)47ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        gm_tqs5p4n2tq19v t15 = gm_f_peek_at_74p8lkq(t14, ((uint64_t)3ULL));
        gm_tqs5p4n2tq19v t16;
        GM_ST(uint8_t, ((uint8_t *)&t16), ((uint8_t)47ULL));
        ((uint8_t *)&t16)[1] = 1;
        uint8_t t17 = (!gm_eqb44cb3cf1n(((uint8_t *)&t15), ((uint8_t *)&t16)));
        gm_l7 = t17;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t18 = gm_l7;
    gm_l2 = t18;
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)2ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 177, 10);
    uint64_t t22 = r20;
    gm_l3 = t22;
    {
        for (;;) {
            void * t23 = gm_l0;
            uint64_t t24 = gm_l3;
            gm_tqs5p4n2tq19v t25 = gm_f_byte_b4v8vul(t23, t24);
            gm_l8 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
            if (!t26) {
                goto gm_lb1;
            }
            uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
            gm_l4 = t27;
            {
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                if (t29) {
                    goto gm_lb1;
                }
                uint8_t t30 = gm_l4;
                uint8_t t31 = ((t30 == ((uint8_t)13ULL)));
                if (t31) {
                    void * t32 = gm_l0;
                    uint64_t t33 = gm_l3;
                    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                    if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 181, 24);
                    uint64_t t36 = r34;
                    gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                    gm_tqs5p4n2tq19v t38;
                    GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)10ULL));
                    ((uint8_t *)&t38)[1] = 1;
                    uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                    if (t39) {
                        goto gm_lb1;
                    }
                    void * t40 = gm_l0;
                    uint64_t t41 = gm_l3;
                    uint64_t t42 = gm_l3;
                    uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                    if (o44) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 182, 25);
                    uint64_t t45 = r43;
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                    gm_b0_1 t47 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t40, t41, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t48 = gm_l3;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                if (o50) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 184, 9);
                uint64_t t51 = r49;
                gm_l3 = t51;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t52 = gm_l2;
    if (t52) {
        void * t53 = gm_l0;
        void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 8) + 8));
        uint64_t t56 = gm_l1;
        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)3ULL), &r57);
        if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 187, 24);
        uint64_t t59 = r57;
        uint64_t t60 = gm_l3;
        uint64_t t61 = (uintptr_t)t59;
        uint64_t t62 = (uintptr_t)t60;
        if (t61 > t62 || t62 > (uintptr_t)t55) gm_trap_slice(t61, t62, t55, gm_srcvmmksi0829pa, 187, 17);
        uint64_t t63 = ((uintptr_t)t60) - (uintptr_t)t59;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(((uint8_t *)t54 + (uintptr_t)t59 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(t63));
        gm_l5 = t64;
        gm_b16_8 t65 = gm_l5;
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s3p0rbs9hc3lg));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
        uint8_t t67 = gm_f_starts_with_6vvt01e(t65, t66);
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t70 = (uintptr_t)((uint64_t)1ULL);
            uint64_t t71 = (uintptr_t)t69;
            if (t70 > t71 || t71 > (uintptr_t)t69) gm_trap_slice(t70, t71, t69, gm_srcvmmksi0829pa, 188, 43);
            uint64_t t72 = ((uintptr_t)t69) - (uintptr_t)((uint64_t)1ULL);
            gm_b16_8 t73;
            GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t68 + (uintptr_t)((uint64_t)1ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
            gm_l5 = t73;
        }
        uint64_t t74 = gm_l3;
        gm_l6 = t74;
        void * t75 = gm_l0;
        uint64_t t76 = gm_l6;
        gm_tqs5p4n2tq19v t77 = gm_f_byte_b4v8vul(t75, t76);
        gm_tqs5p4n2tq19v t78;
        GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)13ULL));
        ((uint8_t *)&t78)[1] = 1;
        uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
        if (t79) {
            uint64_t t80 = gm_l6;
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 190, 36);
            uint64_t t83 = r81;
            gm_l6 = t83;
        }
        void * t84 = gm_l0;
        uint64_t t85 = gm_l6;
        gm_tqs5p4n2tq19v t86 = gm_f_byte_b4v8vul(t84, t85);
        gm_tqs5p4n2tq19v t87;
        GM_ST(uint8_t, ((uint8_t *)&t87), ((uint8_t)10ULL));
        ((uint8_t *)&t87)[1] = 1;
        uint8_t t88 = (gm_eqb44cb3cf1n(((uint8_t *)&t86), ((uint8_t *)&t87)));
        if (t88) {
            uint64_t t89 = gm_l6;
            uint64_t r90; bool o91 = __builtin_add_overflow(t89, ((uint64_t)1ULL), &r90);
            if (o91) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 192, 13);
            uint64_t t92 = r90;
            gm_l6 = t92;
            {
                for (;;) {
                    void * t93 = gm_l0;
                    uint64_t t94 = gm_l6;
                    gm_tqs5p4n2tq19v t95 = gm_f_byte_b4v8vul(t93, t94);
                    gm_tqs5p4n2tq19v t96;
                    GM_ST(uint8_t, ((uint8_t *)&t96), ((uint8_t)32ULL));
                    ((uint8_t *)&t96)[1] = 1;
                    gm_tqs5p4n2tq19v t97;
                    GM_ST(uint8_t, ((uint8_t *)&t97), ((uint8_t)9ULL));
                    ((uint8_t *)&t97)[1] = 1;
                    gm_t5r6k0fdcfsb3 t98;
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 0), t96);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 2), t97);
                    uint8_t t99 = 0;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 0, ((uint8_t *)&t95))) t99 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 2, ((uint8_t *)&t95))) t99 = 1;
                    uint8_t t100 = (uint8_t)(t99);
                    if (!t100) {
                        goto gm_lb4;
                    }
                    {
                        uint64_t t101 = gm_l6;
                        uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                        if (o103) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 193, 50);
                        uint64_t t104 = r102;
                        gm_l6 = t104;
                    }
gm_lb6:;
                }
            }
gm_lb4:;
        }
        void * t105 = gm_l0;
        void * t106 = (void *)(((uint8_t *)t105) + 80);
        void * t107 = gm_l0;
        uint64_t t108 = gm_l1;
        uint64_t t109 = gm_l3;
        gm_tl874t2atnlh3 t110 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t107, t108, t109));
        gm_b16_8 t111 = gm_l5;
        uint64_t t112 = gm_l6;
        if (!((uint64_t)(t112) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 195, 76);
        uint32_t t113 = (uint32_t)t112;
        gm_t3jim1gvsdr87 t114;
        GM_ST(uint32_t, (uint8_t *)&t114 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t114 + 36, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t114 + 0), t110);
        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 16), t111);
        GM_ST(uint32_t, ((uint8_t *)&t114 + 32), t113);
        gm_b0_1 t115 = gm_f_push_o6f0em6_s3ehn79((void *)NULL, cx, NULL, t106, &t114);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t116 = gm_l0;
    uint64_t t117 = gm_l3;
    GM_ST(uint64_t, (((uint8_t *)t116) + 24), t117);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_line_comment_s71u8hq F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* is_doc */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* text */
    uint64_t gm_l6; /* next */
    GM_STACK_CHECK(&F, 669u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 24));
    gm_l1 = t9;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_at_74p8lkq(t10, ((uint64_t)2ULL));
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)47ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        gm_tqs5p4n2tq19v t15 = gm_f_peek_at_74p8lkq(t14, ((uint64_t)3ULL));
        gm_tqs5p4n2tq19v t16;
        GM_ST(uint8_t, ((uint8_t *)&t16), ((uint8_t)47ULL));
        ((uint8_t *)&t16)[1] = 1;
        uint8_t t17 = (!gm_eqb44cb3cf1n(((uint8_t *)&t15), ((uint8_t *)&t16)));
        gm_l7 = t17;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t18 = gm_l7;
    gm_l2 = t18;
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)2ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 177, 10);
    uint64_t t22 = r20;
    gm_l3 = t22;
    {
        for (;;) {
            void * t23 = gm_l0;
            uint64_t t24 = gm_l3;
            gm_tqs5p4n2tq19v t25 = gm_f_byte_b4v8vul(t23, t24);
            gm_l8 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
            if (!t26) {
                goto gm_lb1;
            }
            uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
            gm_l4 = t27;
            {
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                if (t29) {
                    goto gm_lb1;
                }
                uint8_t t30 = gm_l4;
                uint8_t t31 = ((t30 == ((uint8_t)13ULL)));
                if (t31) {
                    void * t32 = gm_l0;
                    uint64_t t33 = gm_l3;
                    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                    if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 181, 24);
                    uint64_t t36 = r34;
                    gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                    gm_tqs5p4n2tq19v t38;
                    GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)10ULL));
                    ((uint8_t *)&t38)[1] = 1;
                    uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                    if (t39) {
                        goto gm_lb1;
                    }
                    void * t40 = gm_l0;
                    uint64_t t41 = gm_l3;
                    uint64_t t42 = gm_l3;
                    uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                    if (o44) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 182, 25);
                    uint64_t t45 = r43;
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                    gm_b0_1 t47 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t40, t41, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t48 = gm_l3;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                if (o50) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 184, 9);
                uint64_t t51 = r49;
                gm_l3 = t51;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t52 = gm_l2;
    if (t52) {
        void * t53 = gm_l0;
        void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 8) + 8));
        uint64_t t56 = gm_l1;
        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)3ULL), &r57);
        if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 187, 24);
        uint64_t t59 = r57;
        uint64_t t60 = gm_l3;
        uint64_t t61 = (uintptr_t)t59;
        uint64_t t62 = (uintptr_t)t60;
        if (t61 > t62 || t62 > (uintptr_t)t55) gm_trap_slice(t61, t62, t55, gm_srcvmmksi0829pa, 187, 17);
        uint64_t t63 = ((uintptr_t)t60) - (uintptr_t)t59;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(((uint8_t *)t54 + (uintptr_t)t59 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(t63));
        gm_l5 = t64;
        gm_b16_8 t65 = gm_l5;
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s3p0rbs9hc3lg));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
        uint8_t t67 = gm_f_starts_with_6vvt01e(t65, t66);
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t70 = (uintptr_t)((uint64_t)1ULL);
            uint64_t t71 = (uintptr_t)t69;
            if (t70 > t71 || t71 > (uintptr_t)t69) gm_trap_slice(t70, t71, t69, gm_srcvmmksi0829pa, 188, 43);
            uint64_t t72 = ((uintptr_t)t69) - (uintptr_t)((uint64_t)1ULL);
            gm_b16_8 t73;
            GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t68 + (uintptr_t)((uint64_t)1ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
            gm_l5 = t73;
        }
        uint64_t t74 = gm_l3;
        gm_l6 = t74;
        void * t75 = gm_l0;
        uint64_t t76 = gm_l6;
        gm_tqs5p4n2tq19v t77 = gm_f_byte_b4v8vul(t75, t76);
        gm_tqs5p4n2tq19v t78;
        GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)13ULL));
        ((uint8_t *)&t78)[1] = 1;
        uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
        if (t79) {
            uint64_t t80 = gm_l6;
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 190, 36);
            uint64_t t83 = r81;
            gm_l6 = t83;
        }
        void * t84 = gm_l0;
        uint64_t t85 = gm_l6;
        gm_tqs5p4n2tq19v t86 = gm_f_byte_b4v8vul(t84, t85);
        gm_tqs5p4n2tq19v t87;
        GM_ST(uint8_t, ((uint8_t *)&t87), ((uint8_t)10ULL));
        ((uint8_t *)&t87)[1] = 1;
        uint8_t t88 = (gm_eqb44cb3cf1n(((uint8_t *)&t86), ((uint8_t *)&t87)));
        if (t88) {
            uint64_t t89 = gm_l6;
            uint64_t r90; bool o91 = __builtin_add_overflow(t89, ((uint64_t)1ULL), &r90);
            if (o91) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 192, 13);
            uint64_t t92 = r90;
            gm_l6 = t92;
            {
                for (;;) {
                    void * t93 = gm_l0;
                    uint64_t t94 = gm_l6;
                    gm_tqs5p4n2tq19v t95 = gm_f_byte_b4v8vul(t93, t94);
                    gm_tqs5p4n2tq19v t96;
                    GM_ST(uint8_t, ((uint8_t *)&t96), ((uint8_t)32ULL));
                    ((uint8_t *)&t96)[1] = 1;
                    gm_tqs5p4n2tq19v t97;
                    GM_ST(uint8_t, ((uint8_t *)&t97), ((uint8_t)9ULL));
                    ((uint8_t *)&t97)[1] = 1;
                    gm_t5r6k0fdcfsb3 t98;
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 0), t96);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 2), t97);
                    uint8_t t99 = 0;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 0, ((uint8_t *)&t95))) t99 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 2, ((uint8_t *)&t95))) t99 = 1;
                    uint8_t t100 = (uint8_t)(t99);
                    if (!t100) {
                        goto gm_lb4;
                    }
                    {
                        uint64_t t101 = gm_l6;
                        uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                        if (o103) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 193, 50);
                        uint64_t t104 = r102;
                        gm_l6 = t104;
                    }
gm_lb6:;
                }
            }
gm_lb4:;
        }
        void * t105 = gm_l0;
        void * t106 = (void *)(((uint8_t *)t105) + 80);
        void * t107 = gm_l0;
        uint64_t t108 = gm_l1;
        uint64_t t109 = gm_l3;
        gm_tl874t2atnlh3 t110 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t107, t108, t109));
        gm_b16_8 t111 = gm_l5;
        uint64_t t112 = gm_l6;
        if (!((uint64_t)(t112) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 195, 76);
        uint32_t t113 = (uint32_t)t112;
        gm_t3jim1gvsdr87 t114;
        GM_ST(uint32_t, (uint8_t *)&t114 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t114 + 36, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t114 + 0), t110);
        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 16), t111);
        GM_ST(uint32_t, ((uint8_t *)&t114 + 32), t113);
        gm_b0_1 t115 = gm_f_push_o6f0em6_s8bq5vr((void *)NULL, cx, NULL, t106, &t114);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t116 = gm_l0;
    uint64_t t117 = gm_l3;
    GM_ST(uint64_t, (((uint8_t *)t116) + 24), t117);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_line_comment_s71u8hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_line_comment_s71u8hq F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* is_doc */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* b */
    gm_b16_8 gm_l5; /* text */
    uint64_t gm_l6; /* next */
    GM_STACK_CHECK(&F, 669u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l7;
    gm_tqs5p4n2tq19v gm_l8;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t8) + 24));
    gm_l1 = t9;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_at_74p8lkq(t10, ((uint64_t)2ULL));
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)47ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        gm_tqs5p4n2tq19v t15 = gm_f_peek_at_74p8lkq(t14, ((uint64_t)3ULL));
        gm_tqs5p4n2tq19v t16;
        GM_ST(uint8_t, ((uint8_t *)&t16), ((uint8_t)47ULL));
        ((uint8_t *)&t16)[1] = 1;
        uint8_t t17 = (!gm_eqb44cb3cf1n(((uint8_t *)&t15), ((uint8_t *)&t16)));
        gm_l7 = t17;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t18 = gm_l7;
    gm_l2 = t18;
    uint64_t t19 = gm_l1;
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)2ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 177, 10);
    uint64_t t22 = r20;
    gm_l3 = t22;
    {
        for (;;) {
            void * t23 = gm_l0;
            uint64_t t24 = gm_l3;
            gm_tqs5p4n2tq19v t25 = gm_f_byte_b4v8vul(t23, t24);
            gm_l8 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
            if (!t26) {
                goto gm_lb1;
            }
            uint8_t t27 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
            gm_l4 = t27;
            {
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                if (t29) {
                    goto gm_lb1;
                }
                uint8_t t30 = gm_l4;
                uint8_t t31 = ((t30 == ((uint8_t)13ULL)));
                if (t31) {
                    void * t32 = gm_l0;
                    uint64_t t33 = gm_l3;
                    uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                    if (o35) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 181, 24);
                    uint64_t t36 = r34;
                    gm_tqs5p4n2tq19v t37 = gm_f_byte_b4v8vul(t32, t36);
                    gm_tqs5p4n2tq19v t38;
                    GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)10ULL));
                    ((uint8_t *)&t38)[1] = 1;
                    uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                    if (t39) {
                        goto gm_lb1;
                    }
                    void * t40 = gm_l0;
                    uint64_t t41 = gm_l3;
                    uint64_t t42 = gm_l3;
                    uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                    if (o44) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 182, 25);
                    uint64_t t45 = r43;
                    gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)gm_c644mb9o5bq));
                    gm_b0_1 t47 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t40, t41, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t48 = gm_l3;
                uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                if (o50) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 184, 9);
                uint64_t t51 = r49;
                gm_l3 = t51;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t52 = gm_l2;
    if (t52) {
        void * t53 = gm_l0;
        void * t54 = GM_LD(void *, (((uint8_t *)t53) + 8));
        uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t53) + 8) + 8));
        uint64_t t56 = gm_l1;
        uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)3ULL), &r57);
        if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 187, 24);
        uint64_t t59 = r57;
        uint64_t t60 = gm_l3;
        uint64_t t61 = (uintptr_t)t59;
        uint64_t t62 = (uintptr_t)t60;
        if (t61 > t62 || t62 > (uintptr_t)t55) gm_trap_slice(t61, t62, t55, gm_srcvmmksi0829pa, 187, 17);
        uint64_t t63 = ((uintptr_t)t60) - (uintptr_t)t59;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(((uint8_t *)t54 + (uintptr_t)t59 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(t63));
        gm_l5 = t64;
        gm_b16_8 t65 = gm_l5;
        gm_b16_8 t66;
        GM_ST(void *, (uint8_t *)&t66, (void *)(gm_s3p0rbs9hc3lg));
        GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(1));
        uint8_t t67 = gm_f_starts_with_6vvt01e(t65, t66);
        if (t67) {
            void * t68 = GM_LD(void *, ((uint8_t *)&gm_l5));
            uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint64_t t70 = (uintptr_t)((uint64_t)1ULL);
            uint64_t t71 = (uintptr_t)t69;
            if (t70 > t71 || t71 > (uintptr_t)t69) gm_trap_slice(t70, t71, t69, gm_srcvmmksi0829pa, 188, 43);
            uint64_t t72 = ((uintptr_t)t69) - (uintptr_t)((uint64_t)1ULL);
            gm_b16_8 t73;
            GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t68 + (uintptr_t)((uint64_t)1ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
            gm_l5 = t73;
        }
        uint64_t t74 = gm_l3;
        gm_l6 = t74;
        void * t75 = gm_l0;
        uint64_t t76 = gm_l6;
        gm_tqs5p4n2tq19v t77 = gm_f_byte_b4v8vul(t75, t76);
        gm_tqs5p4n2tq19v t78;
        GM_ST(uint8_t, ((uint8_t *)&t78), ((uint8_t)13ULL));
        ((uint8_t *)&t78)[1] = 1;
        uint8_t t79 = (gm_eqb44cb3cf1n(((uint8_t *)&t77), ((uint8_t *)&t78)));
        if (t79) {
            uint64_t t80 = gm_l6;
            uint64_t r81; bool o82 = __builtin_add_overflow(t80, ((uint64_t)1ULL), &r81);
            if (o82) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 190, 36);
            uint64_t t83 = r81;
            gm_l6 = t83;
        }
        void * t84 = gm_l0;
        uint64_t t85 = gm_l6;
        gm_tqs5p4n2tq19v t86 = gm_f_byte_b4v8vul(t84, t85);
        gm_tqs5p4n2tq19v t87;
        GM_ST(uint8_t, ((uint8_t *)&t87), ((uint8_t)10ULL));
        ((uint8_t *)&t87)[1] = 1;
        uint8_t t88 = (gm_eqb44cb3cf1n(((uint8_t *)&t86), ((uint8_t *)&t87)));
        if (t88) {
            uint64_t t89 = gm_l6;
            uint64_t r90; bool o91 = __builtin_add_overflow(t89, ((uint64_t)1ULL), &r90);
            if (o91) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 192, 13);
            uint64_t t92 = r90;
            gm_l6 = t92;
            {
                for (;;) {
                    void * t93 = gm_l0;
                    uint64_t t94 = gm_l6;
                    gm_tqs5p4n2tq19v t95 = gm_f_byte_b4v8vul(t93, t94);
                    gm_tqs5p4n2tq19v t96;
                    GM_ST(uint8_t, ((uint8_t *)&t96), ((uint8_t)32ULL));
                    ((uint8_t *)&t96)[1] = 1;
                    gm_tqs5p4n2tq19v t97;
                    GM_ST(uint8_t, ((uint8_t *)&t97), ((uint8_t)9ULL));
                    ((uint8_t *)&t97)[1] = 1;
                    gm_t5r6k0fdcfsb3 t98;
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 0), t96);
                    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t98 + 2), t97);
                    uint8_t t99 = 0;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 0, ((uint8_t *)&t95))) t99 = 1;
                    if (gm_eqb44cb3cf1n(((uint8_t *)&t98) + 2, ((uint8_t *)&t95))) t99 = 1;
                    uint8_t t100 = (uint8_t)(t99);
                    if (!t100) {
                        goto gm_lb4;
                    }
                    {
                        uint64_t t101 = gm_l6;
                        uint64_t r102; bool o103 = __builtin_add_overflow(t101, ((uint64_t)1ULL), &r102);
                        if (o103) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 193, 50);
                        uint64_t t104 = r102;
                        gm_l6 = t104;
                    }
gm_lb6:;
                }
            }
gm_lb4:;
        }
        void * t105 = gm_l0;
        void * t106 = (void *)(((uint8_t *)t105) + 80);
        void * t107 = gm_l0;
        uint64_t t108 = gm_l1;
        uint64_t t109 = gm_l3;
        gm_tl874t2atnlh3 t110 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t107, t108, t109));
        gm_b16_8 t111 = gm_l5;
        uint64_t t112 = gm_l6;
        if (!((uint64_t)(t112) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 195, 76);
        uint32_t t113 = (uint32_t)t112;
        gm_t3jim1gvsdr87 t114;
        GM_ST(uint32_t, (uint8_t *)&t114 + 12, 0);
        GM_ST(uint32_t, (uint8_t *)&t114 + 36, 0);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t114 + 0), t110);
        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 16), t111);
        GM_ST(uint32_t, ((uint8_t *)&t114 + 32), t113);
        gm_b0_1 t115 = gm_f_push_o6f0em6_sso7d0d((void *)NULL, cx, NULL, t106, &t114);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t116 = gm_l0;
    uint64_t t117 = gm_l3;
    GM_ST(uint64_t, (((uint8_t *)t116) + 24), t117);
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_new_lexer_dm12g12(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_new_lexer_dm12g12 F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_trqfvmjtt4sij t5;
    gm_f_list_lpokg1m((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_5o6u5a9((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_2iogcnb((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tc0nbpdhofi37 t8;
    for (size_t i9 = 0; i9 < 3; i9++) GM_ST(uint64_t, (uint8_t *)&t8 + i9 * 8, ((uint64_t)0ULL));
    gm_trqfvmjtt4sij t10;
    gm_f_list_go2qg0b((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 225, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 226, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 228, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 8), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 32), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 120), t7);
    GM_ST(gm_tc0nbpdhofi37, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 160), t8);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 184), t10);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 224), ((uint8_t)0));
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
inline __attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_new_lexer_dm12g12 F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_trqfvmjtt4sij t5;
    gm_f_list_lpokg1m_s3ehn79((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_5o6u5a9_s3ehn79((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_2iogcnb_s3ehn79((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tc0nbpdhofi37 t8;
    for (size_t i9 = 0; i9 < 3; i9++) GM_ST(uint64_t, (uint8_t *)&t8 + i9 * 8, ((uint64_t)0ULL));
    gm_trqfvmjtt4sij t10;
    gm_f_list_go2qg0b_s3ehn79((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 225, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 226, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 228, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 8), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 32), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 120), t7);
    GM_ST(gm_tc0nbpdhofi37, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 160), t8);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 184), t10);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 224), ((uint8_t)0));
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
inline __attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_new_lexer_dm12g12 F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_trqfvmjtt4sij t5;
    gm_f_list_lpokg1m_s8bq5vr((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_5o6u5a9_s8bq5vr((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_2iogcnb_s8bq5vr((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tc0nbpdhofi37 t8;
    for (size_t i9 = 0; i9 < 3; i9++) GM_ST(uint64_t, (uint8_t *)&t8 + i9 * 8, ((uint64_t)0ULL));
    gm_trqfvmjtt4sij t10;
    gm_f_list_go2qg0b_s8bq5vr((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 225, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 226, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 228, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 8), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 32), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 120), t7);
    GM_ST(gm_tc0nbpdhofi37, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 160), t8);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 184), t10);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 224), ((uint8_t)0));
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
inline __attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_new_lexer_dm12g12 F;
    uint32_t gm_l0; /* file */
    gm_b16_8 gm_l1; /* src */
    void * gm_l2; /* diags */
    GM_STACK_CHECK(&F, 240u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_trqfvmjtt4sij t5;
    gm_f_list_lpokg1m_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t6;
    gm_f_list_5o6u5a9_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t7;
    gm_f_list_2iogcnb_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tc0nbpdhofi37 t8;
    for (size_t i9 = 0; i9 < 3; i9++) GM_ST(uint64_t, (uint8_t *)&t8 + i9 * 8, ((uint64_t)0ULL));
    gm_trqfvmjtt4sij t10;
    gm_f_list_go2qg0b_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 225, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 226, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 228, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 8), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 32), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 40), t5);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 80), t6);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 120), t7);
    GM_ST(gm_tc0nbpdhofi37, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 160), t8);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 184), t10);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tmedovnrnumn6 *)gm_out) + 224), ((uint8_t)0));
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
extern __attribute__((aligned(4))) gm_te0mgnjdphs16 gm_f_one_or_two_lava5tu(uint8_t a0, gm_t9qkh0rsooc8d a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_open_bracket_3kcj4k8 F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    gm_tl874t2atnlh3 gm_l2; /* at */
    void * gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)&t3));
    uint64_t t5 = (uint64_t)t4;
    void * t6 = (void *)((((uint8_t *)t2) + 160) + (uintptr_t)t5 * 8);
    gm_l3 = t6;
    void * t7 = gm_l3;
    void * t8 = gm_l3;
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)t8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 585, 5);
    uint64_t t12 = r10;
    GM_ST(uint64_t, ((uint8_t *)t7), t12);
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 120);
    gm_t9qkh0rsooc8d t15 = gm_l1;
    gm_tl874t2atnlh3 t16 = gm_l2;
    gm_t2eb59dvglnle t17;
    GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 0), t15);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t17 + 4), t16);
    gm_b0_1 t18 = gm_f_push_vs3f95a((void *)NULL, cx, NULL, t14, t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_open_bracket_3kcj4k8 F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    gm_tl874t2atnlh3 gm_l2; /* at */
    void * gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)&t3));
    uint64_t t5 = (uint64_t)t4;
    void * t6 = (void *)((((uint8_t *)t2) + 160) + (uintptr_t)t5 * 8);
    gm_l3 = t6;
    void * t7 = gm_l3;
    void * t8 = gm_l3;
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)t8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 585, 5);
    uint64_t t12 = r10;
    GM_ST(uint64_t, ((uint8_t *)t7), t12);
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 120);
    gm_t9qkh0rsooc8d t15 = gm_l1;
    gm_tl874t2atnlh3 t16 = gm_l2;
    gm_t2eb59dvglnle t17;
    GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 0), t15);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t17 + 4), t16);
    gm_b0_1 t18 = gm_f_push_vs3f95a_s3ehn79((void *)NULL, cx, NULL, t14, t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_open_bracket_3kcj4k8 F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    gm_tl874t2atnlh3 gm_l2; /* at */
    void * gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)&t3));
    uint64_t t5 = (uint64_t)t4;
    void * t6 = (void *)((((uint8_t *)t2) + 160) + (uintptr_t)t5 * 8);
    gm_l3 = t6;
    void * t7 = gm_l3;
    void * t8 = gm_l3;
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)t8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 585, 5);
    uint64_t t12 = r10;
    GM_ST(uint64_t, ((uint8_t *)t7), t12);
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 120);
    gm_t9qkh0rsooc8d t15 = gm_l1;
    gm_tl874t2atnlh3 t16 = gm_l2;
    gm_t2eb59dvglnle t17;
    GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 0), t15);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t17 + 4), t16);
    gm_b0_1 t18 = gm_f_push_vs3f95a_s8bq5vr((void *)NULL, cx, NULL, t14, t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_open_bracket_3kcj4k8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_open_bracket_3kcj4k8 F;
    void * gm_l0; /* lx */
    gm_t9qkh0rsooc8d gm_l1; /* kind */
    gm_tl874t2atnlh3 gm_l2; /* at */
    void * gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)&t3));
    uint64_t t5 = (uint64_t)t4;
    void * t6 = (void *)((((uint8_t *)t2) + 160) + (uintptr_t)t5 * 8);
    gm_l3 = t6;
    void * t7 = gm_l3;
    void * t8 = gm_l3;
    uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)t8));
    uint64_t r10; bool o11 = __builtin_add_overflow(t9, ((uint64_t)1ULL), &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 585, 5);
    uint64_t t12 = r10;
    GM_ST(uint64_t, ((uint8_t *)t7), t12);
    void * t13 = gm_l0;
    void * t14 = (void *)(((uint8_t *)t13) + 120);
    gm_t9qkh0rsooc8d t15 = gm_l1;
    gm_tl874t2atnlh3 t16 = gm_l2;
    gm_t2eb59dvglnle t17;
    GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t17 + 0), t15);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t17 + 4), t16);
    gm_b0_1 t18 = gm_f_push_vs3f95a_sso7d0d((void *)NULL, cx, NULL, t14, t17);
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
extern __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_opener_8hqhoc3(gm_t9qkh0rsooc8d a0);
extern __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_72bostn(void * a0);
extern __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_at_74p8lkq(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_run_v26is74(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_v26is74 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* end */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t2eb59dvglnle gm_l5; /* b */
    GM_STACK_CHECK(&F, 668u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_srh29phg8b30r));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
    uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
    if (t13) {
        void * t14 = gm_l0;
        GM_ST(uint64_t, (((uint8_t *)t14) + 24), ((uint64_t)3ULL));
    }
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 40);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t19 = (uint64_t)(t18 / ((uint64_t)4ULL));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)16ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_i65s8oj((void *)NULL, cx, NULL, t16, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t24 = gm_l0;
                gm_b0_1 t25 = gm_f_skip_trivia_014s7ai((void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t26 = gm_l0;
                gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
                gm_l6 = t27;
                uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t28) {
                    uint8_t t29 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l1 = t29;
                } else {
                    goto gm_lb1;
                }
                void * t30 = gm_l0;
                uint8_t t31 = gm_l1;
                gm_b0_1 t32 = gm_f_lex_token_h8g44s4((void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t33 = gm_l0;
    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
    gm_l2 = t34;
    void * t35 = gm_l0;
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 120));
    gm_l3 = t36;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l4;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb4;
            }
            {
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t42 = gm_l4;
                {
                    {
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l5 = t43;
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, (((uint8_t *)t44) + 32));
                        gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
                        gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l5));
                        gm_t9qkh0rsooc8d t48 = gm_f_opener_8hqhoc3(t47);
                        gm_b16_8 t49 = gm_f_punct_text_ov4r40u(t48);
                        gm_tnpifv20irnph t50;
                        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t49);
                        gm_b16_8 t51 = gm_f_format_t32jdqr((void *)NULL, cx, NULL, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                        gm_b0_1 t53 = gm_f_report_eardf07((void *)NULL, cx, NULL, t45, t46, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 108, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t54 = gm_l4;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t55;
        }
    }
gm_lb4:;
    {
        void * t56 = gm_l0;
        void * t57 = (void *)(((uint8_t *)t56) + 40);
        void * t58 = gm_l0;
        uint64_t t59 = gm_l2;
        uint64_t t60 = gm_l2;
        gm_t3fcbuehh3bs2 t61;
        GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)9ULL));
        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t58, t59, t60));
        gm_tm4pc0emhrv1g t63;
        GM_ST(uint32_t, (uint8_t *)&t63 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t63 + 0), t61);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t63 + 32), t62);
        gm_b0_1 t64 = gm_f_push_pnf14h1((void *)NULL, cx, NULL, t57, &t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t65 = gm_l0;
        void * t66 = gm_l0;
        void * t67 = gm_l0;
        gm_trqfvmjtt4sij t68 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t65) + 40));
        gm_trqfvmjtt4sij t69 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t66) + 80));
        gm_trqfvmjtt4sij t70 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t67) + 184));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 0), t68);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 40), t69);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 80), t70);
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
__attribute__((aligned(4))) void gm_f_run_v26is74_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_v26is74 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* end */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t2eb59dvglnle gm_l5; /* b */
    GM_STACK_CHECK(&F, 668u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_srh29phg8b30r));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
    uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
    if (t13) {
        void * t14 = gm_l0;
        GM_ST(uint64_t, (((uint8_t *)t14) + 24), ((uint64_t)3ULL));
    }
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 40);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t19 = (uint64_t)(t18 / ((uint64_t)4ULL));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)16ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_i65s8oj_s3ehn79((void *)NULL, cx, NULL, t16, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t24 = gm_l0;
                gm_b0_1 t25 = gm_f_skip_trivia_014s7ai_s3ehn79((void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t26 = gm_l0;
                gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
                gm_l6 = t27;
                uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t28) {
                    uint8_t t29 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l1 = t29;
                } else {
                    goto gm_lb1;
                }
                void * t30 = gm_l0;
                uint8_t t31 = gm_l1;
                gm_b0_1 t32 = gm_f_lex_token_h8g44s4_s3ehn79((void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t33 = gm_l0;
    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
    gm_l2 = t34;
    void * t35 = gm_l0;
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 120));
    gm_l3 = t36;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l4;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb4;
            }
            {
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t42 = gm_l4;
                {
                    {
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l5 = t43;
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, (((uint8_t *)t44) + 32));
                        gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
                        gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l5));
                        gm_t9qkh0rsooc8d t48 = gm_f_opener_8hqhoc3(t47);
                        gm_b16_8 t49 = gm_f_punct_text_ov4r40u(t48);
                        gm_tnpifv20irnph t50;
                        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t49);
                        gm_b16_8 t51 = gm_f_format_t32jdqr_s3ehn79((void *)NULL, cx, NULL, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                        gm_b0_1 t53 = gm_f_report_eardf07_s3ehn79((void *)NULL, cx, NULL, t45, t46, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 108, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t54 = gm_l4;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t55;
        }
    }
gm_lb4:;
    {
        void * t56 = gm_l0;
        void * t57 = (void *)(((uint8_t *)t56) + 40);
        void * t58 = gm_l0;
        uint64_t t59 = gm_l2;
        uint64_t t60 = gm_l2;
        gm_t3fcbuehh3bs2 t61;
        GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)9ULL));
        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t58, t59, t60));
        gm_tm4pc0emhrv1g t63;
        GM_ST(uint32_t, (uint8_t *)&t63 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t63 + 0), t61);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t63 + 32), t62);
        gm_b0_1 t64 = gm_f_push_pnf14h1_s3ehn79((void *)NULL, cx, NULL, t57, &t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t65 = gm_l0;
        void * t66 = gm_l0;
        void * t67 = gm_l0;
        gm_trqfvmjtt4sij t68 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t65) + 40));
        gm_trqfvmjtt4sij t69 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t66) + 80));
        gm_trqfvmjtt4sij t70 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t67) + 184));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 0), t68);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 40), t69);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 80), t70);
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
__attribute__((aligned(4))) void gm_f_run_v26is74_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_v26is74 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* end */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t2eb59dvglnle gm_l5; /* b */
    GM_STACK_CHECK(&F, 668u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_srh29phg8b30r));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
    uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
    if (t13) {
        void * t14 = gm_l0;
        GM_ST(uint64_t, (((uint8_t *)t14) + 24), ((uint64_t)3ULL));
    }
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 40);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t19 = (uint64_t)(t18 / ((uint64_t)4ULL));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)16ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_i65s8oj_s8bq5vr((void *)NULL, cx, NULL, t16, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t24 = gm_l0;
                gm_b0_1 t25 = gm_f_skip_trivia_014s7ai_s8bq5vr((void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t26 = gm_l0;
                gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
                gm_l6 = t27;
                uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t28) {
                    uint8_t t29 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l1 = t29;
                } else {
                    goto gm_lb1;
                }
                void * t30 = gm_l0;
                uint8_t t31 = gm_l1;
                gm_b0_1 t32 = gm_f_lex_token_h8g44s4_s8bq5vr((void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t33 = gm_l0;
    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
    gm_l2 = t34;
    void * t35 = gm_l0;
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 120));
    gm_l3 = t36;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l4;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb4;
            }
            {
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t42 = gm_l4;
                {
                    {
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l5 = t43;
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, (((uint8_t *)t44) + 32));
                        gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
                        gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l5));
                        gm_t9qkh0rsooc8d t48 = gm_f_opener_8hqhoc3(t47);
                        gm_b16_8 t49 = gm_f_punct_text_ov4r40u(t48);
                        gm_tnpifv20irnph t50;
                        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t49);
                        gm_b16_8 t51 = gm_f_format_t32jdqr_s8bq5vr((void *)NULL, cx, NULL, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                        gm_b0_1 t53 = gm_f_report_eardf07_s8bq5vr((void *)NULL, cx, NULL, t45, t46, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 108, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t54 = gm_l4;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t55;
        }
    }
gm_lb4:;
    {
        void * t56 = gm_l0;
        void * t57 = (void *)(((uint8_t *)t56) + 40);
        void * t58 = gm_l0;
        uint64_t t59 = gm_l2;
        uint64_t t60 = gm_l2;
        gm_t3fcbuehh3bs2 t61;
        GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)9ULL));
        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t58, t59, t60));
        gm_tm4pc0emhrv1g t63;
        GM_ST(uint32_t, (uint8_t *)&t63 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t63 + 0), t61);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t63 + 32), t62);
        gm_b0_1 t64 = gm_f_push_pnf14h1_s8bq5vr((void *)NULL, cx, NULL, t57, &t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t65 = gm_l0;
        void * t66 = gm_l0;
        void * t67 = gm_l0;
        gm_trqfvmjtt4sij t68 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t65) + 40));
        gm_trqfvmjtt4sij t69 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t66) + 80));
        gm_trqfvmjtt4sij t70 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t67) + 184));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 0), t68);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 40), t69);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 80), t70);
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
__attribute__((aligned(4))) void gm_f_run_v26is74_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_v26is74 F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    uint64_t gm_l2; /* end */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t2eb59dvglnle gm_l5; /* b */
    GM_STACK_CHECK(&F, 668u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l6;
    void * t10 = gm_l0;
    gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t10) + 8));
    gm_b16_8 t12;
    GM_ST(void *, (uint8_t *)&t12, (void *)(gm_srh29phg8b30r));
    GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(3));
    uint8_t t13 = gm_f_starts_with_6vvt01e(t11, t12);
    if (t13) {
        void * t14 = gm_l0;
        GM_ST(uint64_t, (((uint8_t *)t14) + 24), ((uint64_t)3ULL));
    }
    void * t15 = gm_l0;
    void * t16 = (void *)(((uint8_t *)t15) + 40);
    void * t17 = gm_l0;
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t17) + 8) + 8));
    if (((uint64_t)4ULL) == 0) gm_trap("division by zero", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t19 = (uint64_t)(t18 / ((uint64_t)4ULL));
    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)16ULL), &r20);
    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 101, 23);
    uint64_t t22 = r20;
    gm_b0_1 t23 = gm_f_reserve_i65s8oj_sso7d0d((void *)NULL, cx, NULL, t16, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t24 = gm_l0;
                gm_b0_1 t25 = gm_f_skip_trivia_014s7ai_sso7d0d((void *)NULL, cx, NULL, t24);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t26 = gm_l0;
                gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
                gm_l6 = t27;
                uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
                if (t28) {
                    uint8_t t29 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
                    gm_l1 = t29;
                } else {
                    goto gm_lb1;
                }
                void * t30 = gm_l0;
                uint8_t t31 = gm_l1;
                gm_b0_1 t32 = gm_f_lex_token_h8g44s4_sso7d0d((void *)NULL, cx, NULL, t30, t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t33 = gm_l0;
    uint64_t t34 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
    gm_l2 = t34;
    void * t35 = gm_l0;
    gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 120));
    gm_l3 = t36;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l4;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb4;
            }
            {
                void * t40 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t42 = gm_l4;
                {
                    {
                        gm_t2eb59dvglnle t43 = GM_LD(gm_t2eb59dvglnle, (((uint8_t *)t40) + (uintptr_t)t42 * 16));
                        gm_l5 = t43;
                        void * t44 = gm_l0;
                        void * t45 = GM_LD(void *, (((uint8_t *)t44) + 32));
                        gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l5) + 4));
                        gm_t9qkh0rsooc8d t47 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l5));
                        gm_t9qkh0rsooc8d t48 = gm_f_opener_8hqhoc3(t47);
                        gm_b16_8 t49 = gm_f_punct_text_ov4r40u(t48);
                        gm_tnpifv20irnph t50;
                        GM_ST(gm_b16_8, ((uint8_t *)&t50 + 0), t49);
                        gm_b16_8 t51 = gm_f_format_t32jdqr_sso7d0d((void *)NULL, cx, NULL, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                        gm_b0_1 t53 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t45, t46, t52);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 108, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t54 = gm_l4;
            uint64_t t55 = (uint64_t)((uint64_t)t54 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t55;
        }
    }
gm_lb4:;
    {
        void * t56 = gm_l0;
        void * t57 = (void *)(((uint8_t *)t56) + 40);
        void * t58 = gm_l0;
        uint64_t t59 = gm_l2;
        uint64_t t60 = gm_l2;
        gm_t3fcbuehh3bs2 t61;
        GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)9ULL));
        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t58, t59, t60));
        gm_tm4pc0emhrv1g t63;
        GM_ST(uint32_t, (uint8_t *)&t63 + 44, 0);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t63 + 0), t61);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t63 + 32), t62);
        gm_b0_1 t64 = gm_f_push_pnf14h1_sso7d0d((void *)NULL, cx, NULL, t57, &t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t65 = gm_l0;
        void * t66 = gm_l0;
        void * t67 = gm_l0;
        gm_trqfvmjtt4sij t68 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t65) + 40));
        gm_trqfvmjtt4sij t69 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t66) + 80));
        gm_trqfvmjtt4sij t70 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t67) + 184));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 0), t68);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 40), t69);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr8dvlu9ik4gj *)gm_out) + 80), t70);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_scan_ident_h1b2n4u(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_scan_ident_h1b2n4u F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* start */
    uint8_t gm_l2; /* c */
    GM_STACK_CHECK(&F, 202u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l3;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 24));
    gm_l1 = t6;
    {
        for (;;) {
            void * t7 = gm_l0;
            gm_tqs5p4n2tq19v t8 = gm_f_peek_72bostn(t7);
            gm_l3 = t8;
            uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t9) {
                goto gm_lb1;
            }
            uint8_t t10 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l2 = t10;
            {
                uint8_t t11 = gm_l2;
                uint8_t t12 = gm_f_is_ident_cont_317fpdb(t11);
                uint8_t t13 = (uint8_t)!t12;
                if (t13) {
                    goto gm_lb1;
                }
                void * t14 = gm_l0;
                void * t15 = gm_l0;
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 24));
                uint64_t r17; bool o18 = __builtin_add_overflow(t16, ((uint64_t)1ULL), &r17);
                if (o18) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 324, 9);
                uint64_t t19 = r17;
                GM_ST(uint64_t, (((uint8_t *)t14) + 24), t19);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 8));
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
    uint64_t t23 = gm_l1;
    void * t24 = gm_l0;
    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
    uint64_t t26 = (uintptr_t)t23;
    uint64_t t27 = (uintptr_t)t25;
    if (t26 > t27 || t27 > (uintptr_t)t22) gm_trap_slice(t26, t27, t22, gm_srcvmmksi0829pa, 326, 5);
    uint64_t t28 = ((uintptr_t)t25) - (uintptr_t)t23;
    gm_b16_8 t29;
    GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t21 + (uintptr_t)t23 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
    F.ret = t29;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_scan_punct_ecrh51c(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_scan_punct_ecrh51c F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* first */
    uint8_t gm_l2; /* a1 */
    uint8_t gm_l3; /* a2 */
    uint8_t gm_l4; /* a3 */
    gm_t9qkh0rsooc8d gm_l5; /* p */
    uint64_t gm_l6; /* len */
    gm_t6ofeqo2h242p gm_l7; /* fl */
    GM_STACK_CHECK_SHALLOW(&F, 1576u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l8;
    gm_tqs5p4n2tq19v gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_te0mgnjdphs16 gm_l11;
    gm_te0mgnjdphs16 gm_l12;
    gm_te0mgnjdphs16 gm_l13;
    gm_te0mgnjdphs16 gm_l14;
    gm_te0mgnjdphs16 gm_l15;
    gm_te0mgnjdphs16 gm_l16;
    gm_te0mgnjdphs16 gm_l17;
    gm_te0mgnjdphs16 gm_l18;
    gm_te0mgnjdphs16 gm_l19;
    gm_te0mgnjdphs16 gm_l20;
    gm_te0mgnjdphs16 gm_l21;
    gm_te0mgnjdphs16 gm_l22;
    gm_te0mgnjdphs16 gm_l23;
    gm_te0mgnjdphs16 gm_l24;
    gm_te0mgnjdphs16 gm_l25;
    gm_te0mgnjdphs16 gm_l26;
    gm_te0mgnjdphs16 gm_l27;
    gm_te0mgnjdphs16 gm_l28;
    gm_te0mgnjdphs16 gm_l29;
    gm_te0mgnjdphs16 gm_l30;
    gm_te0mgnjdphs16 gm_l31;
    gm_te0mgnjdphs16 gm_l32;
    gm_te0mgnjdphs16 gm_l33;
    gm_te0mgnjdphs16 gm_l34;
    gm_te0mgnjdphs16 gm_l35;
    gm_te0mgnjdphs16 gm_l36;
    gm_te0mgnjdphs16 gm_l37;
    gm_te0mgnjdphs16 gm_l38;
    gm_te0mgnjdphs16 gm_l39;
    gm_te0mgnjdphs16 gm_l40;
    {
        void * t47 = gm_l0;
        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 8));
        uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 8) + 8));
        void * t50 = gm_l0;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
        if ((uintptr_t)t51 >= (uintptr_t)(t49)) gm_trap_index((uintptr_t)t51, t49, gm_srcvmmksi0829pa, 399, 14);
        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t51 * 1));
        gm_l1 = t52;
        void * t53 = gm_l0;
        gm_tqs5p4n2tq19v t54 = gm_f_peek_at_74p8lkq(t53, ((uint64_t)1ULL));
        gm_l8 = t54;
        uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
        if (t55) {
            uint8_t t56 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
            gm_l2 = t56;
        } else {
            gm_l2 = ((uint8_t)0ULL);
        }
        void * t57 = gm_l0;
        gm_tqs5p4n2tq19v t58 = gm_f_peek_at_74p8lkq(t57, ((uint64_t)2ULL));
        gm_l9 = t58;
        uint8_t t59 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
        if (t59) {
            uint8_t t60 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
            gm_l3 = t60;
        } else {
            gm_l3 = ((uint8_t)0ULL);
        }
        void * t61 = gm_l0;
        gm_tqs5p4n2tq19v t62 = gm_f_peek_at_74p8lkq(t61, ((uint64_t)3ULL));
        gm_l10 = t62;
        uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
        if (t63) {
            uint8_t t64 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
            gm_l4 = t64;
        } else {
            gm_l4 = ((uint8_t)0ULL);
        }
        gm_t9qkh0rsooc8d t65;
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
        gm_l5 = t65;
        gm_l6 = ((uint64_t)1ULL);
        {
            {
                {
                    {
                        {
                            uint8_t t66 = gm_l1;
                            uint8_t t67 = ((t66 == ((uint8_t)43ULL)));
                            if (!t67) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t68 = gm_l1;
                            uint8_t t69 = ((t68 == ((uint8_t)45ULL)));
                            if (!t69) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        {
                            uint8_t t70 = gm_l1;
                            uint8_t t71 = ((t70 == ((uint8_t)42ULL)));
                            if (!t71) {
                                goto gm_lb6;
                            }
                            goto gm_lb3;
                        }
gm_lb6:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    uint8_t t72 = gm_l1;
                    gm_t6ofeqo2h242p t73 = gm_f_flavors_qsu4oq0(t72);
                    gm_l7 = t73;
                    {
                        {
                            uint8_t t74 = gm_l1;
                            uint8_t t75 = ((t74 == ((uint8_t)45ULL)));
                            if (!t75) {
                                goto gm_lb8;
                            }
                            uint8_t t76 = gm_l2;
                            uint8_t t77 = ((t76 == ((uint8_t)45ULL)));
                            if (!t77) {
                                goto gm_lb8;
                            }
                            uint8_t t78 = gm_l3;
                            uint8_t t79 = ((t78 == ((uint8_t)45ULL)));
                            if (!t79) {
                                goto gm_lb8;
                            }
                            gm_t9qkh0rsooc8d t80;
                            GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)53ULL));
                            gm_te0mgnjdphs16 t81;
                            GM_ST(uint8_t, (uint8_t *)&t81 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t81 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t81 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t81 + 0), t80);
                            GM_ST(uint64_t, ((uint8_t *)&t81 + 8), ((uint64_t)3ULL));
                            gm_l11 = t81;
                            gm_t9qkh0rsooc8d t82 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l11));
                            gm_l5 = t82;
                            uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                            gm_l6 = t83;
                            goto gm_lb7;
                        }
gm_lb8:;
                        {
                            {
                                uint8_t t84 = gm_l1;
                                uint8_t t85 = ((t84 == ((uint8_t)45ULL)));
                                if (!t85) {
                                    goto gm_lb10;
                                }
                                uint8_t t86 = gm_l2;
                                uint8_t t87 = ((t86 == ((uint8_t)62ULL)));
                                if (!t87) {
                                    goto gm_lb10;
                                }
                                gm_t9qkh0rsooc8d t88;
                                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)61ULL));
                                gm_te0mgnjdphs16 t89;
                                GM_ST(uint8_t, (uint8_t *)&t89 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t89 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t89 + 4, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t89 + 0), t88);
                                GM_ST(uint64_t, ((uint8_t *)&t89 + 8), ((uint64_t)2ULL));
                                gm_l12 = t89;
                                gm_t9qkh0rsooc8d t90 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l12));
                                gm_l5 = t90;
                                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                gm_l6 = t91;
                                goto gm_lb9;
                            }
gm_lb10:;
                            uint8_t t92 = gm_l2;
                            uint8_t t93 = ((t92 == ((uint8_t)61ULL)));
                            if (t93) {
                                gm_t9qkh0rsooc8d t94 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l7) + 1));
                                gm_te0mgnjdphs16 t95;
                                GM_ST(uint8_t, (uint8_t *)&t95 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t95 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t95 + 4, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t95 + 0), t94);
                                GM_ST(uint64_t, ((uint8_t *)&t95 + 8), ((uint64_t)2ULL));
                                gm_l13 = t95;
                                gm_t9qkh0rsooc8d t96 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l13));
                                gm_l5 = t96;
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                gm_l6 = t97;
                            } else {
                                {
                                    {
                                        uint8_t t98 = gm_l2;
                                        uint8_t t99 = ((t98 == ((uint8_t)37ULL)));
                                        if (!t99) {
                                            goto gm_lb12;
                                        }
                                        uint8_t t100 = gm_l3;
                                        uint8_t t101 = ((t100 == ((uint8_t)61ULL)));
                                        if (!t101) {
                                            goto gm_lb12;
                                        }
                                        gm_t9qkh0rsooc8d t102 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l7) + 5));
                                        gm_te0mgnjdphs16 t103;
                                        GM_ST(uint8_t, (uint8_t *)&t103 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t103 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t103 + 4, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t103 + 0), t102);
                                        GM_ST(uint64_t, ((uint8_t *)&t103 + 8), ((uint64_t)3ULL));
                                        gm_l14 = t103;
                                        gm_t9qkh0rsooc8d t104 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l14));
                                        gm_l5 = t104;
                                        uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                        gm_l6 = t105;
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    uint8_t t106 = gm_l2;
                                    uint8_t t107 = ((t106 == ((uint8_t)37ULL)));
                                    if (t107) {
                                        gm_t9qkh0rsooc8d t108 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l7) + 2));
                                        gm_te0mgnjdphs16 t109;
                                        GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t109 + 4, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t109 + 0), t108);
                                        GM_ST(uint64_t, ((uint8_t *)&t109 + 8), ((uint64_t)2ULL));
                                        gm_l15 = t109;
                                        gm_t9qkh0rsooc8d t110 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l15));
                                        gm_l5 = t110;
                                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        gm_l6 = t111;
                                    } else {
                                        {
                                            {
                                                uint8_t t112 = gm_l2;
                                                uint8_t t113 = ((t112 == ((uint8_t)124ULL)));
                                                if (!t113) {
                                                    goto gm_lb14;
                                                }
                                                uint8_t t114 = gm_l3;
                                                uint8_t t115 = ((t114 == ((uint8_t)61ULL)));
                                                if (!t115) {
                                                    goto gm_lb14;
                                                }
                                                gm_t9qkh0rsooc8d t116 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l7) + 6));
                                                gm_te0mgnjdphs16 t117;
                                                GM_ST(uint8_t, (uint8_t *)&t117 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t117 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t117 + 4, 0);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t117 + 0), t116);
                                                GM_ST(uint64_t, ((uint8_t *)&t117 + 8), ((uint64_t)3ULL));
                                                gm_l16 = t117;
                                                gm_t9qkh0rsooc8d t118 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l16));
                                                gm_l5 = t118;
                                                uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                gm_l6 = t119;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            uint8_t t120 = gm_l2;
                                            uint8_t t121 = ((t120 == ((uint8_t)124ULL)));
                                            if (t121) {
                                                gm_t9qkh0rsooc8d t122 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l7) + 3));
                                                gm_te0mgnjdphs16 t123;
                                                GM_ST(uint8_t, (uint8_t *)&t123 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t123 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t123 + 4, 0);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t123 + 0), t122);
                                                GM_ST(uint64_t, ((uint8_t *)&t123 + 8), ((uint64_t)2ULL));
                                                gm_l17 = t123;
                                                gm_t9qkh0rsooc8d t124 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l17));
                                                gm_l5 = t124;
                                                uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                                                gm_l6 = t125;
                                            } else {
                                                uint8_t t126 = gm_l2;
                                                uint8_t t127 = ((t126 == ((uint8_t)63ULL)));
                                                if (t127) {
                                                    gm_t9qkh0rsooc8d t128 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l7) + 4));
                                                    gm_te0mgnjdphs16 t129;
                                                    GM_ST(uint8_t, (uint8_t *)&t129 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t129 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t129 + 4, 0);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t129 + 0), t128);
                                                    GM_ST(uint64_t, ((uint8_t *)&t129 + 8), ((uint64_t)2ULL));
                                                    gm_l18 = t129;
                                                    gm_t9qkh0rsooc8d t130 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l18));
                                                    gm_l5 = t130;
                                                    uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                                                    gm_l6 = t131;
                                                } else {
                                                    gm_t9qkh0rsooc8d t132 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l7));
                                                    gm_l5 = t132;
                                                }
                                            }
                                        }
gm_lb13:;
                                    }
                                }
gm_lb11:;
                            }
                        }
gm_lb9:;
                    }
gm_lb7:;
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t133 = gm_l1;
                    uint8_t t134 = ((t133 == ((uint8_t)47ULL)));
                    if (!t134) {
                        goto gm_lb15;
                    }
                    uint8_t t135 = gm_l2;
                    uint8_t t136 = ((t135 == ((uint8_t)61ULL)));
                    gm_t9qkh0rsooc8d t137;
                    GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)26ULL));
                    gm_t9qkh0rsooc8d t138;
                    GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)3ULL));
                    gm_te0mgnjdphs16 t139 = gm_f_one_or_two_lava5tu(t136, t137, t138);
                    gm_l19 = t139;
                    gm_t9qkh0rsooc8d t140 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l19));
                    gm_l5 = t140;
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                    gm_l6 = t141;
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t142 = gm_l1;
                    uint8_t t143 = ((t142 == ((uint8_t)37ULL)));
                    if (!t143) {
                        goto gm_lb16;
                    }
                    uint8_t t144 = gm_l2;
                    uint8_t t145 = ((t144 == ((uint8_t)61ULL)));
                    gm_t9qkh0rsooc8d t146;
                    GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)27ULL));
                    gm_t9qkh0rsooc8d t147;
                    GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)4ULL));
                    gm_te0mgnjdphs16 t148 = gm_f_one_or_two_lava5tu(t145, t146, t147);
                    gm_l20 = t148;
                    gm_t9qkh0rsooc8d t149 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l20));
                    gm_l5 = t149;
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                    gm_l6 = t150;
                    goto gm_lb1;
                }
gm_lb16:;
                {
                    uint8_t t151 = gm_l1;
                    uint8_t t152 = ((t151 == ((uint8_t)60ULL)));
                    if (!t152) {
                        goto gm_lb17;
                    }
                    uint8_t t153 = gm_l2;
                    uint8_t t154 = ((t153 == ((uint8_t)60ULL)));
                    if (t154) {
                        {
                            {
                                uint8_t t155 = gm_l3;
                                uint8_t t156 = ((t155 == ((uint8_t)37ULL)));
                                if (!t156) {
                                    goto gm_lb19;
                                }
                                uint8_t t157 = gm_l4;
                                uint8_t t158 = ((t157 == ((uint8_t)61ULL)));
                                if (!t158) {
                                    goto gm_lb19;
                                }
                                gm_t9qkh0rsooc8d t159;
                                GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)36ULL));
                                gm_te0mgnjdphs16 t160;
                                GM_ST(uint8_t, (uint8_t *)&t160 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t160 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t160 + 4, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t160 + 0), t159);
                                GM_ST(uint64_t, ((uint8_t *)&t160 + 8), ((uint64_t)4ULL));
                                gm_l21 = t160;
                                gm_t9qkh0rsooc8d t161 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l21));
                                gm_l5 = t161;
                                uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                                gm_l6 = t162;
                                goto gm_lb18;
                            }
gm_lb19:;
                            {
                                {
                                    uint8_t t163 = gm_l3;
                                    uint8_t t164 = ((t163 == ((uint8_t)124ULL)));
                                    if (!t164) {
                                        goto gm_lb21;
                                    }
                                    uint8_t t165 = gm_l4;
                                    uint8_t t166 = ((t165 == ((uint8_t)61ULL)));
                                    if (!t166) {
                                        goto gm_lb21;
                                    }
                                    gm_t9qkh0rsooc8d t167;
                                    GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)40ULL));
                                    gm_te0mgnjdphs16 t168;
                                    GM_ST(uint8_t, (uint8_t *)&t168 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t168 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t168 + 4, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t168 + 0), t167);
                                    GM_ST(uint64_t, ((uint8_t *)&t168 + 8), ((uint64_t)4ULL));
                                    gm_l22 = t168;
                                    gm_t9qkh0rsooc8d t169 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l22));
                                    gm_l5 = t169;
                                    uint64_t t170 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                                    gm_l6 = t170;
                                    goto gm_lb20;
                                }
gm_lb21:;
                                uint8_t t171 = gm_l3;
                                uint8_t t172 = ((t171 == ((uint8_t)37ULL)));
                                if (t172) {
                                    gm_t9qkh0rsooc8d t173;
                                    GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)13ULL));
                                    gm_te0mgnjdphs16 t174;
                                    GM_ST(uint8_t, (uint8_t *)&t174 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t174 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t174 + 4, 0);
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t174 + 0), t173);
                                    GM_ST(uint64_t, ((uint8_t *)&t174 + 8), ((uint64_t)3ULL));
                                    gm_l23 = t174;
                                    gm_t9qkh0rsooc8d t175 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l23));
                                    gm_l5 = t175;
                                    uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                    gm_l6 = t176;
                                } else {
                                    uint8_t t177 = gm_l3;
                                    uint8_t t178 = ((t177 == ((uint8_t)124ULL)));
                                    if (t178) {
                                        gm_t9qkh0rsooc8d t179;
                                        GM_ST(uint8_t, ((uint8_t *)&t179 + 0), ((uint8_t)17ULL));
                                        gm_te0mgnjdphs16 t180;
                                        GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t180 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t180 + 4, 0);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t180 + 0), t179);
                                        GM_ST(uint64_t, ((uint8_t *)&t180 + 8), ((uint64_t)3ULL));
                                        gm_l24 = t180;
                                        gm_t9qkh0rsooc8d t181 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l24));
                                        gm_l5 = t181;
                                        uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                        gm_l6 = t182;
                                    } else {
                                        uint8_t t183 = gm_l3;
                                        uint8_t t184 = ((t183 == ((uint8_t)63ULL)));
                                        if (t184) {
                                            gm_t9qkh0rsooc8d t185;
                                            GM_ST(uint8_t, ((uint8_t *)&t185 + 0), ((uint8_t)21ULL));
                                            gm_te0mgnjdphs16 t186;
                                            GM_ST(uint8_t, (uint8_t *)&t186 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t186 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t186 + 4, 0);
                                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t186 + 0), t185);
                                            GM_ST(uint64_t, ((uint8_t *)&t186 + 8), ((uint64_t)3ULL));
                                            gm_l25 = t186;
                                            gm_t9qkh0rsooc8d t187 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l25));
                                            gm_l5 = t187;
                                            uint64_t t188 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                            gm_l6 = t188;
                                        } else {
                                            uint8_t t189 = gm_l3;
                                            uint8_t t190 = ((t189 == ((uint8_t)61ULL)));
                                            if (t190) {
                                                gm_t9qkh0rsooc8d t191;
                                                GM_ST(uint8_t, ((uint8_t *)&t191 + 0), ((uint8_t)28ULL));
                                                gm_te0mgnjdphs16 t192;
                                                GM_ST(uint8_t, (uint8_t *)&t192 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t192 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t192 + 4, 0);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t192 + 0), t191);
                                                GM_ST(uint64_t, ((uint8_t *)&t192 + 8), ((uint64_t)3ULL));
                                                gm_l26 = t192;
                                                gm_t9qkh0rsooc8d t193 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l26));
                                                gm_l5 = t193;
                                                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                                gm_l6 = t194;
                                            } else {
                                                gm_t9qkh0rsooc8d t195;
                                                GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)5ULL));
                                                gm_te0mgnjdphs16 t196;
                                                GM_ST(uint8_t, (uint8_t *)&t196 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t196 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t196 + 4, 0);
                                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t196 + 0), t195);
                                                GM_ST(uint64_t, ((uint8_t *)&t196 + 8), ((uint64_t)2ULL));
                                                gm_l27 = t196;
                                                gm_t9qkh0rsooc8d t197 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l27));
                                                gm_l5 = t197;
                                                uint64_t t198 = GM_LD(uint64_t, (((uint8_t *)&gm_l27) + 8));
                                                gm_l6 = t198;
                                            }
                                        }
                                    }
                                }
                            }
gm_lb20:;
                        }
gm_lb18:;
                    } else {
                        uint8_t t199 = gm_l2;
                        uint8_t t200 = ((t199 == ((uint8_t)61ULL)));
                        if (t200) {
                            gm_t9qkh0rsooc8d t201;
                            GM_ST(uint8_t, ((uint8_t *)&t201 + 0), ((uint8_t)42ULL));
                            gm_te0mgnjdphs16 t202;
                            GM_ST(uint8_t, (uint8_t *)&t202 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t202 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t202 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t202 + 0), t201);
                            GM_ST(uint64_t, ((uint8_t *)&t202 + 8), ((uint64_t)2ULL));
                            gm_l28 = t202;
                            gm_t9qkh0rsooc8d t203 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l28));
                            gm_l5 = t203;
                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            gm_l6 = t204;
                        } else {
                            gm_t9qkh0rsooc8d t205;
                            GM_ST(uint8_t, ((uint8_t *)&t205 + 0), ((uint8_t)41ULL));
                            gm_l5 = t205;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t206 = gm_l1;
                    uint8_t t207 = ((t206 == ((uint8_t)62ULL)));
                    if (!t207) {
                        goto gm_lb22;
                    }
                    {
                        {
                            uint8_t t208 = gm_l2;
                            uint8_t t209 = ((t208 == ((uint8_t)62ULL)));
                            if (!t209) {
                                goto gm_lb24;
                            }
                            uint8_t t210 = gm_l3;
                            uint8_t t211 = ((t210 == ((uint8_t)61ULL)));
                            if (!t211) {
                                goto gm_lb24;
                            }
                            gm_t9qkh0rsooc8d t212;
                            GM_ST(uint8_t, ((uint8_t *)&t212 + 0), ((uint8_t)29ULL));
                            gm_te0mgnjdphs16 t213;
                            GM_ST(uint8_t, (uint8_t *)&t213 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t213 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t213 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t213 + 0), t212);
                            GM_ST(uint64_t, ((uint8_t *)&t213 + 8), ((uint64_t)3ULL));
                            gm_l29 = t213;
                            gm_t9qkh0rsooc8d t214 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l29));
                            gm_l5 = t214;
                            uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&gm_l29) + 8));
                            gm_l6 = t215;
                            goto gm_lb23;
                        }
gm_lb24:;
                        uint8_t t216 = gm_l2;
                        uint8_t t217 = ((t216 == ((uint8_t)62ULL)));
                        if (t217) {
                            gm_t9qkh0rsooc8d t218;
                            GM_ST(uint8_t, ((uint8_t *)&t218 + 0), ((uint8_t)6ULL));
                            gm_te0mgnjdphs16 t219;
                            GM_ST(uint8_t, (uint8_t *)&t219 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t219 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t219 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t219 + 0), t218);
                            GM_ST(uint64_t, ((uint8_t *)&t219 + 8), ((uint64_t)2ULL));
                            gm_l30 = t219;
                            gm_t9qkh0rsooc8d t220 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l30));
                            gm_l5 = t220;
                            uint64_t t221 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                            gm_l6 = t221;
                        } else {
                            uint8_t t222 = gm_l2;
                            uint8_t t223 = ((t222 == ((uint8_t)61ULL)));
                            if (t223) {
                                gm_t9qkh0rsooc8d t224;
                                GM_ST(uint8_t, ((uint8_t *)&t224 + 0), ((uint8_t)44ULL));
                                gm_te0mgnjdphs16 t225;
                                GM_ST(uint8_t, (uint8_t *)&t225 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t225 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t225 + 4, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t225 + 0), t224);
                                GM_ST(uint64_t, ((uint8_t *)&t225 + 8), ((uint64_t)2ULL));
                                gm_l31 = t225;
                                gm_t9qkh0rsooc8d t226 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l31));
                                gm_l5 = t226;
                                uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l31) + 8));
                                gm_l6 = t227;
                            } else {
                                gm_t9qkh0rsooc8d t228;
                                GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)43ULL));
                                gm_l5 = t228;
                            }
                        }
                    }
gm_lb23:;
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t229 = gm_l1;
                    uint8_t t230 = ((t229 == ((uint8_t)38ULL)));
                    if (!t230) {
                        goto gm_lb25;
                    }
                    uint8_t t231 = gm_l2;
                    uint8_t t232 = ((t231 == ((uint8_t)61ULL)));
                    gm_t9qkh0rsooc8d t233;
                    GM_ST(uint8_t, ((uint8_t *)&t233 + 0), ((uint8_t)30ULL));
                    gm_t9qkh0rsooc8d t234;
                    GM_ST(uint8_t, ((uint8_t *)&t234 + 0), ((uint8_t)7ULL));
                    gm_te0mgnjdphs16 t235 = gm_f_one_or_two_lava5tu(t232, t233, t234);
                    gm_l32 = t235;
                    gm_t9qkh0rsooc8d t236 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l32));
                    gm_l5 = t236;
                    uint64_t t237 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                    gm_l6 = t237;
                    goto gm_lb1;
                }
gm_lb25:;
                {
                    uint8_t t238 = gm_l1;
                    uint8_t t239 = ((t238 == ((uint8_t)124ULL)));
                    if (!t239) {
                        goto gm_lb26;
                    }
                    uint8_t t240 = gm_l2;
                    uint8_t t241 = ((t240 == ((uint8_t)61ULL)));
                    gm_t9qkh0rsooc8d t242;
                    GM_ST(uint8_t, ((uint8_t *)&t242 + 0), ((uint8_t)31ULL));
                    gm_t9qkh0rsooc8d t243;
                    GM_ST(uint8_t, ((uint8_t *)&t243 + 0), ((uint8_t)8ULL));
                    gm_te0mgnjdphs16 t244 = gm_f_one_or_two_lava5tu(t241, t242, t243);
                    gm_l33 = t244;
                    gm_t9qkh0rsooc8d t245 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l33));
                    gm_l5 = t245;
                    uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                    gm_l6 = t246;
                    goto gm_lb1;
                }
gm_lb26:;
            }
            {
                {
                    uint8_t t247 = gm_l1;
                    uint8_t t248 = ((t247 == ((uint8_t)126ULL)));
                    if (!t248) {
                        goto gm_lb27;
                    }
                    uint8_t t249 = gm_l2;
                    uint8_t t250 = ((t249 == ((uint8_t)61ULL)));
                    gm_t9qkh0rsooc8d t251;
                    GM_ST(uint8_t, ((uint8_t *)&t251 + 0), ((uint8_t)32ULL));
                    gm_t9qkh0rsooc8d t252;
                    GM_ST(uint8_t, ((uint8_t *)&t252 + 0), ((uint8_t)9ULL));
                    gm_te0mgnjdphs16 t253 = gm_f_one_or_two_lava5tu(t250, t251, t252);
                    gm_l34 = t253;
                    gm_t9qkh0rsooc8d t254 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l34));
                    gm_l5 = t254;
                    uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    gm_l6 = t255;
                    goto gm_lb1;
                }
gm_lb27:;
                {
                    uint8_t t256 = gm_l1;
                    uint8_t t257 = ((t256 == ((uint8_t)61ULL)));
                    if (!t257) {
                        goto gm_lb28;
                    }
                    uint8_t t258 = gm_l2;
                    uint8_t t259 = ((t258 == ((uint8_t)62ULL)));
                    gm_t9qkh0rsooc8d t260;
                    GM_ST(uint8_t, ((uint8_t *)&t260 + 0), ((uint8_t)60ULL));
                    gm_t9qkh0rsooc8d t261;
                    GM_ST(uint8_t, ((uint8_t *)&t261 + 0), ((uint8_t)22ULL));
                    gm_te0mgnjdphs16 t262 = gm_f_one_or_two_lava5tu(t259, t260, t261);
                    gm_l35 = t262;
                    gm_t9qkh0rsooc8d t263 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l35));
                    gm_l5 = t263;
                    uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                    gm_l6 = t264;
                    goto gm_lb1;
                }
gm_lb28:;
                {
                    uint8_t t265 = gm_l1;
                    uint8_t t266 = ((t265 == ((uint8_t)46ULL)));
                    if (!t266) {
                        goto gm_lb29;
                    }
                    {
                        {
                            uint8_t t267 = gm_l2;
                            uint8_t t268 = ((t267 == ((uint8_t)46ULL)));
                            if (!t268) {
                                goto gm_lb31;
                            }
                            uint8_t t269 = gm_l3;
                            uint8_t t270 = ((t269 == ((uint8_t)46ULL)));
                            if (!t270) {
                                goto gm_lb31;
                            }
                            gm_t9qkh0rsooc8d t271;
                            GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)52ULL));
                            gm_te0mgnjdphs16 t272;
                            GM_ST(uint8_t, (uint8_t *)&t272 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t272 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t272 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t272 + 0), t271);
                            GM_ST(uint64_t, ((uint8_t *)&t272 + 8), ((uint64_t)3ULL));
                            gm_l36 = t272;
                            gm_t9qkh0rsooc8d t273 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l36));
                            gm_l5 = t273;
                            uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            gm_l6 = t274;
                            goto gm_lb30;
                        }
gm_lb31:;
                        {
                            {
                                uint8_t t275 = gm_l2;
                                uint8_t t276 = ((t275 == ((uint8_t)46ULL)));
                                if (!t276) {
                                    goto gm_lb33;
                                }
                                uint8_t t277 = gm_l3;
                                uint8_t t278 = ((t277 == ((uint8_t)61ULL)));
                                if (!t278) {
                                    goto gm_lb33;
                                }
                                gm_t9qkh0rsooc8d t279;
                                GM_ST(uint8_t, ((uint8_t *)&t279 + 0), ((uint8_t)51ULL));
                                gm_te0mgnjdphs16 t280;
                                GM_ST(uint8_t, (uint8_t *)&t280 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t280 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t280 + 4, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t280 + 0), t279);
                                GM_ST(uint64_t, ((uint8_t *)&t280 + 8), ((uint64_t)3ULL));
                                gm_l37 = t280;
                                gm_t9qkh0rsooc8d t281 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l37));
                                gm_l5 = t281;
                                uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                gm_l6 = t282;
                                goto gm_lb32;
                            }
gm_lb33:;
                            uint8_t t283 = gm_l2;
                            uint8_t t284 = ((t283 == ((uint8_t)46ULL)));
                            if (t284) {
                                gm_t9qkh0rsooc8d t285;
                                GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)50ULL));
                                gm_te0mgnjdphs16 t286;
                                GM_ST(uint8_t, (uint8_t *)&t286 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t286 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t286 + 4, 0);
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t286 + 0), t285);
                                GM_ST(uint64_t, ((uint8_t *)&t286 + 8), ((uint64_t)2ULL));
                                gm_l38 = t286;
                                gm_t9qkh0rsooc8d t287 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l38));
                                gm_l5 = t287;
                                uint64_t t288 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                gm_l6 = t288;
                            } else {
                                gm_t9qkh0rsooc8d t289;
                                GM_ST(uint8_t, ((uint8_t *)&t289 + 0), ((uint8_t)59ULL));
                                gm_l5 = t289;
                            }
                        }
gm_lb32:;
                    }
gm_lb30:;
                    goto gm_lb1;
                }
gm_lb29:;
            }
            {
                {
                    uint8_t t290 = gm_l1;
                    uint8_t t291 = ((t290 == ((uint8_t)58ULL)));
                    if (!t291) {
                        goto gm_lb34;
                    }
                    uint8_t t292 = gm_l2;
                    uint8_t t293 = ((t292 == ((uint8_t)58ULL)));
                    if (t293) {
                        gm_t9qkh0rsooc8d t294;
                        GM_ST(uint8_t, ((uint8_t *)&t294 + 0), ((uint8_t)54ULL));
                        gm_te0mgnjdphs16 t295;
                        GM_ST(uint8_t, (uint8_t *)&t295 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t295 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t295 + 4, 0);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t295 + 0), t294);
                        GM_ST(uint64_t, ((uint8_t *)&t295 + 8), ((uint64_t)2ULL));
                        gm_l39 = t295;
                        gm_t9qkh0rsooc8d t296 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l39));
                        gm_l5 = t296;
                        uint64_t t297 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                        gm_l6 = t297;
                    } else {
                        uint8_t t298 = gm_l2;
                        uint8_t t299 = ((t298 == ((uint8_t)61ULL)));
                        if (t299) {
                            gm_t9qkh0rsooc8d t300;
                            GM_ST(uint8_t, ((uint8_t *)&t300 + 0), ((uint8_t)55ULL));
                            gm_te0mgnjdphs16 t301;
                            GM_ST(uint8_t, (uint8_t *)&t301 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t301 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t301 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t301 + 0), t300);
                            GM_ST(uint64_t, ((uint8_t *)&t301 + 8), ((uint64_t)2ULL));
                            gm_l40 = t301;
                            gm_t9qkh0rsooc8d t302 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&gm_l40));
                            gm_l5 = t302;
                            uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                            gm_l6 = t303;
                        } else {
                            gm_t9qkh0rsooc8d t304;
                            GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)56ULL));
                            gm_l5 = t304;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb34:;
                {
                    uint8_t t305 = gm_l1;
                    uint8_t t306 = ((t305 == ((uint8_t)63ULL)));
                    if (!t306) {
                        goto gm_lb35;
                    }
                    gm_t9qkh0rsooc8d t307;
                    GM_ST(uint8_t, ((uint8_t *)&t307 + 0), ((uint8_t)45ULL));
                    gm_l5 = t307;
                    goto gm_lb1;
                }
gm_lb35:;
                {
                    uint8_t t308 = gm_l1;
                    uint8_t t309 = ((t308 == ((uint8_t)33ULL)));
                    if (!t309) {
                        goto gm_lb36;
                    }
                    gm_t9qkh0rsooc8d t310;
                    GM_ST(uint8_t, ((uint8_t *)&t310 + 0), ((uint8_t)46ULL));
                    gm_l5 = t310;
                    goto gm_lb1;
                }
gm_lb36:;
                {
                    uint8_t t311 = gm_l1;
                    uint8_t t312 = ((t311 == ((uint8_t)94ULL)));
                    if (!t312) {
                        goto gm_lb37;
                    }
                    gm_t9qkh0rsooc8d t313;
                    GM_ST(uint8_t, ((uint8_t *)&t313 + 0), ((uint8_t)47ULL));
                    gm_l5 = t313;
                    goto gm_lb1;
                }
gm_lb37:;
                {
                    uint8_t t314 = gm_l1;
                    uint8_t t315 = ((t314 == ((uint8_t)44ULL)));
                    if (!t315) {
                        goto gm_lb38;
                    }
                    gm_t9qkh0rsooc8d t316;
                    GM_ST(uint8_t, ((uint8_t *)&t316 + 0), ((uint8_t)57ULL));
                    gm_l5 = t316;
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t317 = gm_l1;
                    uint8_t t318 = ((t317 == ((uint8_t)40ULL)));
                    if (!t318) {
                        goto gm_lb39;
                    }
                    gm_t9qkh0rsooc8d t319;
                    GM_ST(uint8_t, ((uint8_t *)&t319 + 0), ((uint8_t)62ULL));
                    gm_l5 = t319;
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    uint8_t t320 = gm_l1;
                    uint8_t t321 = ((t320 == ((uint8_t)41ULL)));
                    if (!t321) {
                        goto gm_lb40;
                    }
                    gm_t9qkh0rsooc8d t322;
                    GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)63ULL));
                    gm_l5 = t322;
                    goto gm_lb1;
                }
gm_lb40:;
            }
            {
                {
                    uint8_t t323 = gm_l1;
                    uint8_t t324 = ((t323 == ((uint8_t)91ULL)));
                    if (!t324) {
                        goto gm_lb41;
                    }
                    gm_t9qkh0rsooc8d t325;
                    GM_ST(uint8_t, ((uint8_t *)&t325 + 0), ((uint8_t)64ULL));
                    gm_l5 = t325;
                    goto gm_lb1;
                }
gm_lb41:;
                {
                    uint8_t t326 = gm_l1;
                    uint8_t t327 = ((t326 == ((uint8_t)93ULL)));
                    if (!t327) {
                        goto gm_lb42;
                    }
                    gm_t9qkh0rsooc8d t328;
                    GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)65ULL));
                    gm_l5 = t328;
                    goto gm_lb1;
                }
gm_lb42:;
                {
                    uint8_t t329 = gm_l1;
                    uint8_t t330 = ((t329 == ((uint8_t)123ULL)));
                    if (!t330) {
                        goto gm_lb43;
                    }
                    gm_t9qkh0rsooc8d t331;
                    GM_ST(uint8_t, ((uint8_t *)&t331 + 0), ((uint8_t)66ULL));
                    gm_l5 = t331;
                    goto gm_lb1;
                }
gm_lb43:;
                {
                    uint8_t t332 = gm_l1;
                    uint8_t t333 = ((t332 == ((uint8_t)125ULL)));
                    if (!t333) {
                        goto gm_lb44;
                    }
                    gm_t9qkh0rsooc8d t334;
                    GM_ST(uint8_t, ((uint8_t *)&t334 + 0), ((uint8_t)67ULL));
                    gm_l5 = t334;
                    goto gm_lb1;
                }
gm_lb44:;
                {
                    gm_taari1s0m51a7 t335;
                    memset(&t335, 0, sizeof t335);
                    F.ret = t335;
                    goto gm_fret;
                }
gm_lb45:;
                gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 405, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t336 = gm_l0;
        void * t337 = gm_l0;
        uint64_t t338 = GM_LD(uint64_t, (((uint8_t *)t337) + 24));
        uint64_t t339 = gm_l6;
        uint64_t r340; bool o341 = __builtin_add_overflow(t338, t339, &r340);
        if (o341) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 500, 5);
        uint64_t t342 = r340;
        GM_ST(uint64_t, (((uint8_t *)t336) + 24), t342);
        gm_t9qkh0rsooc8d t343 = gm_l5;
        gm_taari1s0m51a7 t344;
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t344), t343);
        ((uint8_t *)&t344)[1] = 1;
        F.ret = t344;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_second_word_end_dpnj7g8(void * a0, uint64_t a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_second_word_end_dpnj7g8 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* from */
    gm_b16_8 gm_l2; /* word */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* b */
    uint64_t gm_l5; /* end */
    uint8_t gm_l6; /* c */
    GM_STACK_CHECK(&F, 463u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l7;
    uint64_t gm_l8;
    gm_tf5srh4mp4b3i gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    uint64_t t9 = gm_l1;
    gm_l3 = t9;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                uint64_t t11 = gm_l3;
                gm_tqs5p4n2tq19v t12 = gm_f_byte_b4v8vul(t10, t11);
                gm_l7 = t12;
                uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
                if (t13) {
                    uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    gm_l4 = t14;
                } else {
                    goto gm_lb1;
                }
                uint8_t t15 = gm_l4;
                gm_tqs5p4n2tq19v t16;
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)32ULL));
                GM_ST(uint8_t, ((uint8_t *)&t16 + 1), ((uint8_t)9ULL));
                uint8_t t17 = 0;
                if (gm_eqjmccqdb90f(((uint8_t *)&t16) + 0, ((uint8_t *)&t15))) t17 = 1;
                if (gm_eqjmccqdb90f(((uint8_t *)&t16) + 1, ((uint8_t *)&t15))) t17 = 1;
                uint8_t t18 = (uint8_t)(t17);
                if (t18) {
                    uint64_t t19 = gm_l3;
                    uint64_t r20; bool o21 = __builtin_add_overflow(t19, ((uint64_t)1ULL), &r20);
                    if (o21) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 241, 13);
                    uint64_t t22 = r20;
                    gm_l3 = t22;
                } else {
                    {
                        {
                            uint8_t t23 = gm_l4;
                            uint8_t t24 = ((t23 == ((uint8_t)47ULL)));
                            if (!t24) {
                                goto gm_lb5;
                            }
                            void * t25 = gm_l0;
                            uint64_t t26 = gm_l3;
                            uint64_t r27; bool o28 = __builtin_add_overflow(t26, ((uint64_t)1ULL), &r27);
                            if (o28) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 242, 40);
                            uint64_t t29 = r27;
                            gm_tqs5p4n2tq19v t30 = gm_f_byte_b4v8vul(t25, t29);
                            gm_tqs5p4n2tq19v t31;
                            GM_ST(uint8_t, ((uint8_t *)&t31), ((uint8_t)42ULL));
                            ((uint8_t *)&t31)[1] = 1;
                            uint8_t t32 = (gm_eqb44cb3cf1n(((uint8_t *)&t30), ((uint8_t *)&t31)));
                            if (!t32) {
                                goto gm_lb5;
                            }
                            void * t33 = gm_l0;
                            gm_b16_8 t34 = GM_LD(gm_b16_8, (((uint8_t *)t33) + 8));
                            uint64_t t35 = gm_l3;
                            gm_tf5srh4mp4b3i t36 = gm_f_inline_comment_end_8i5h1eq(t34, t35);
                            gm_l9 = t36;
                            uint8_t t37 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                            if (t37) {
                                uint64_t t38 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                                gm_l8 = t38;
                            } else {
                                gm_tf5srh4mp4b3i t39;
                                memset(&t39, 0, sizeof t39);
                                F.ret = t39;
                                goto gm_fret;
                            }
                            uint64_t t40 = gm_l8;
                            gm_l3 = t40;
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
    uint64_t t41 = gm_l3;
    uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r43; bool o44 = __builtin_add_overflow(t41, t42, &r43);
    if (o44) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 248, 12);
    uint64_t t45 = r43;
    gm_l5 = t45;
    void * t46 = gm_l0;
    void * t47 = GM_LD(void *, (((uint8_t *)t46) + 8));
    uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 8) + 8));
    uint64_t t49 = gm_l3;
    uint64_t t50 = (uintptr_t)t49;
    uint64_t t51 = (uintptr_t)t48;
    if (t50 > t51 || t51 > (uintptr_t)t48) gm_trap_slice(t50, t51, t48, gm_srcvmmksi0829pa, 249, 12);
    uint64_t t52 = ((uintptr_t)t48) - (uintptr_t)t49;
    gm_b16_8 t53;
    GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
    gm_b16_8 t54 = gm_l2;
    uint8_t t55 = gm_f_starts_with_6vvt01e(t53, t54);
    uint8_t t56 = (uint8_t)!t55;
    if (t56) {
        gm_tf5srh4mp4b3i t57;
        memset(&t57, 0, sizeof t57);
        F.ret = t57;
        goto gm_fret;
    }
    {
        {
            void * t58 = gm_l0;
            uint64_t t59 = gm_l5;
            gm_tqs5p4n2tq19v t60 = gm_f_byte_b4v8vul(t58, t59);
            gm_l10 = t60;
            uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
            if (!t61) {
                goto gm_lb7;
            }
            uint8_t t62 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
            gm_l6 = t62;
            uint8_t t63 = gm_l6;
            uint8_t t64 = gm_f_is_ident_cont_317fpdb(t63);
            if (t64) {
                gm_tf5srh4mp4b3i t65;
                memset(&t65, 0, sizeof t65);
                F.ret = t65;
                goto gm_fret;
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    uint64_t t66 = gm_l5;
    gm_tf5srh4mp4b3i t67;
    GM_ST(uint8_t, (uint8_t *)&t67 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t67 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t67 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t67), t66);
    ((uint8_t *)&t67)[8] = 1;
    F.ret = t67;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_skip_trivia_014s7ai F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    gm_tqs5p4n2tq19v gm_l2; /* next */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l3;
    {
        for (;;) {
            void * t14 = gm_l0;
            gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
            gm_l3 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t16) {
                goto gm_lb1;
            }
            uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l1 = t17;
            {
                {
                    {
                        {
                            {
                                uint8_t t18 = gm_l1;
                                uint8_t t19 = ((t18 == ((uint8_t)32ULL)));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t20 = gm_l1;
                                uint8_t t21 = ((t20 == ((uint8_t)9ULL)));
                                if (!t21) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t22 = gm_l0;
                        void * t23 = gm_l0;
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t23) + 24));
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 138, 30);
                        uint64_t t27 = r25;
                        GM_ST(uint64_t, (((uint8_t *)t22) + 24), t27);
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t28 = gm_l1;
                        uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                        if (!t29) {
                            goto gm_lb9;
                        }
                        void * t30 = gm_l0;
                        void * t31 = (void *)(((uint8_t *)t30) + 184);
                        void * t32 = gm_l0;
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 24));
                        if (!((uint64_t)(t33) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 140, 38);
                        uint32_t t34 = (uint32_t)t33;
                        gm_b0_1 t35 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t31, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t36 = gm_l0;
                        void * t37 = gm_l0;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 141, 17);
                        uint64_t t41 = r39;
                        GM_ST(uint64_t, (((uint8_t *)t36) + 24), t41);
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint8_t t42 = gm_l1;
                        uint8_t t43 = ((t42 == ((uint8_t)13ULL)));
                        if (!t43) {
                            goto gm_lb10;
                        }
                        void * t44 = gm_l0;
                        gm_tqs5p4n2tq19v t45 = gm_f_peek_at_74p8lkq(t44, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t46;
                        GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)10ULL));
                        ((uint8_t *)&t46)[1] = 1;
                        uint8_t t47 = (gm_eqb44cb3cf1n(((uint8_t *)&t45), ((uint8_t *)&t46)));
                        if (t47) {
                            void * t48 = gm_l0;
                            void * t49 = (void *)(((uint8_t *)t48) + 184);
                            void * t50 = gm_l0;
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
                            if (!((uint64_t)(t51) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 145, 42);
                            uint32_t t52 = (uint32_t)t51;
                            gm_b0_1 t53 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t49, t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t54 = gm_l0;
                            void * t55 = gm_l0;
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                            uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)2ULL), &r57);
                            if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 146, 21);
                            uint64_t t59 = r57;
                            GM_ST(uint64_t, (((uint8_t *)t54) + 24), t59);
                        } else {
                            void * t60 = gm_l0;
                            gm_b0_1 t61 = gm_f_lone_cr_ktb0jvm((void *)NULL, cx, NULL, t60);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t62 = gm_l1;
                        uint8_t t63 = ((t62 == ((uint8_t)47ULL)));
                        if (!t63) {
                            goto gm_lb11;
                        }
                        void * t64 = gm_l0;
                        gm_tqs5p4n2tq19v t65 = gm_f_peek_at_74p8lkq(t64, ((uint64_t)1ULL));
                        gm_l2 = t65;
                        gm_tqs5p4n2tq19v t66 = gm_l2;
                        gm_tqs5p4n2tq19v t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67), ((uint8_t)47ULL));
                        ((uint8_t *)&t67)[1] = 1;
                        uint8_t t68 = (gm_eqb44cb3cf1n(((uint8_t *)&t66), ((uint8_t *)&t67)));
                        if (t68) {
                            void * t69 = gm_l0;
                            gm_b0_1 t70 = gm_f_line_comment_s71u8hq((void *)NULL, cx, NULL, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            gm_tqs5p4n2tq19v t71 = gm_l2;
                            gm_tqs5p4n2tq19v t72;
                            GM_ST(uint8_t, ((uint8_t *)&t72), ((uint8_t)42ULL));
                            ((uint8_t *)&t72)[1] = 1;
                            uint8_t t73 = (gm_eqb44cb3cf1n(((uint8_t *)&t71), ((uint8_t *)&t72)));
                            if (t73) {
                                void * t74 = gm_l0;
                                gm_b0_1 t75 = gm_f_block_comment_fvce7qt((void *)NULL, cx, NULL, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb11:;
                    {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 137, 9);
                }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_skip_trivia_014s7ai F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    gm_tqs5p4n2tq19v gm_l2; /* next */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l3;
    {
        for (;;) {
            void * t14 = gm_l0;
            gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
            gm_l3 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t16) {
                goto gm_lb1;
            }
            uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l1 = t17;
            {
                {
                    {
                        {
                            {
                                uint8_t t18 = gm_l1;
                                uint8_t t19 = ((t18 == ((uint8_t)32ULL)));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t20 = gm_l1;
                                uint8_t t21 = ((t20 == ((uint8_t)9ULL)));
                                if (!t21) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t22 = gm_l0;
                        void * t23 = gm_l0;
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t23) + 24));
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 138, 30);
                        uint64_t t27 = r25;
                        GM_ST(uint64_t, (((uint8_t *)t22) + 24), t27);
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t28 = gm_l1;
                        uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                        if (!t29) {
                            goto gm_lb9;
                        }
                        void * t30 = gm_l0;
                        void * t31 = (void *)(((uint8_t *)t30) + 184);
                        void * t32 = gm_l0;
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 24));
                        if (!((uint64_t)(t33) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 140, 38);
                        uint32_t t34 = (uint32_t)t33;
                        gm_b0_1 t35 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t31, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t36 = gm_l0;
                        void * t37 = gm_l0;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 141, 17);
                        uint64_t t41 = r39;
                        GM_ST(uint64_t, (((uint8_t *)t36) + 24), t41);
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint8_t t42 = gm_l1;
                        uint8_t t43 = ((t42 == ((uint8_t)13ULL)));
                        if (!t43) {
                            goto gm_lb10;
                        }
                        void * t44 = gm_l0;
                        gm_tqs5p4n2tq19v t45 = gm_f_peek_at_74p8lkq(t44, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t46;
                        GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)10ULL));
                        ((uint8_t *)&t46)[1] = 1;
                        uint8_t t47 = (gm_eqb44cb3cf1n(((uint8_t *)&t45), ((uint8_t *)&t46)));
                        if (t47) {
                            void * t48 = gm_l0;
                            void * t49 = (void *)(((uint8_t *)t48) + 184);
                            void * t50 = gm_l0;
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
                            if (!((uint64_t)(t51) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 145, 42);
                            uint32_t t52 = (uint32_t)t51;
                            gm_b0_1 t53 = gm_f_push_im9d4ro_s3ehn79((void *)NULL, cx, NULL, t49, t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t54 = gm_l0;
                            void * t55 = gm_l0;
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                            uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)2ULL), &r57);
                            if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 146, 21);
                            uint64_t t59 = r57;
                            GM_ST(uint64_t, (((uint8_t *)t54) + 24), t59);
                        } else {
                            void * t60 = gm_l0;
                            gm_b0_1 t61 = gm_f_lone_cr_ktb0jvm_s3ehn79((void *)NULL, cx, NULL, t60);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t62 = gm_l1;
                        uint8_t t63 = ((t62 == ((uint8_t)47ULL)));
                        if (!t63) {
                            goto gm_lb11;
                        }
                        void * t64 = gm_l0;
                        gm_tqs5p4n2tq19v t65 = gm_f_peek_at_74p8lkq(t64, ((uint64_t)1ULL));
                        gm_l2 = t65;
                        gm_tqs5p4n2tq19v t66 = gm_l2;
                        gm_tqs5p4n2tq19v t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67), ((uint8_t)47ULL));
                        ((uint8_t *)&t67)[1] = 1;
                        uint8_t t68 = (gm_eqb44cb3cf1n(((uint8_t *)&t66), ((uint8_t *)&t67)));
                        if (t68) {
                            void * t69 = gm_l0;
                            gm_b0_1 t70 = gm_f_line_comment_s71u8hq_s3ehn79((void *)NULL, cx, NULL, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            gm_tqs5p4n2tq19v t71 = gm_l2;
                            gm_tqs5p4n2tq19v t72;
                            GM_ST(uint8_t, ((uint8_t *)&t72), ((uint8_t)42ULL));
                            ((uint8_t *)&t72)[1] = 1;
                            uint8_t t73 = (gm_eqb44cb3cf1n(((uint8_t *)&t71), ((uint8_t *)&t72)));
                            if (t73) {
                                void * t74 = gm_l0;
                                gm_b0_1 t75 = gm_f_block_comment_fvce7qt_s3ehn79((void *)NULL, cx, NULL, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb11:;
                    {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 137, 9);
                }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_skip_trivia_014s7ai F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    gm_tqs5p4n2tq19v gm_l2; /* next */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l3;
    {
        for (;;) {
            void * t14 = gm_l0;
            gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
            gm_l3 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t16) {
                goto gm_lb1;
            }
            uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l1 = t17;
            {
                {
                    {
                        {
                            {
                                uint8_t t18 = gm_l1;
                                uint8_t t19 = ((t18 == ((uint8_t)32ULL)));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t20 = gm_l1;
                                uint8_t t21 = ((t20 == ((uint8_t)9ULL)));
                                if (!t21) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t22 = gm_l0;
                        void * t23 = gm_l0;
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t23) + 24));
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 138, 30);
                        uint64_t t27 = r25;
                        GM_ST(uint64_t, (((uint8_t *)t22) + 24), t27);
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t28 = gm_l1;
                        uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                        if (!t29) {
                            goto gm_lb9;
                        }
                        void * t30 = gm_l0;
                        void * t31 = (void *)(((uint8_t *)t30) + 184);
                        void * t32 = gm_l0;
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 24));
                        if (!((uint64_t)(t33) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 140, 38);
                        uint32_t t34 = (uint32_t)t33;
                        gm_b0_1 t35 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t31, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t36 = gm_l0;
                        void * t37 = gm_l0;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 141, 17);
                        uint64_t t41 = r39;
                        GM_ST(uint64_t, (((uint8_t *)t36) + 24), t41);
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint8_t t42 = gm_l1;
                        uint8_t t43 = ((t42 == ((uint8_t)13ULL)));
                        if (!t43) {
                            goto gm_lb10;
                        }
                        void * t44 = gm_l0;
                        gm_tqs5p4n2tq19v t45 = gm_f_peek_at_74p8lkq(t44, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t46;
                        GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)10ULL));
                        ((uint8_t *)&t46)[1] = 1;
                        uint8_t t47 = (gm_eqb44cb3cf1n(((uint8_t *)&t45), ((uint8_t *)&t46)));
                        if (t47) {
                            void * t48 = gm_l0;
                            void * t49 = (void *)(((uint8_t *)t48) + 184);
                            void * t50 = gm_l0;
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
                            if (!((uint64_t)(t51) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 145, 42);
                            uint32_t t52 = (uint32_t)t51;
                            gm_b0_1 t53 = gm_f_push_im9d4ro_s8bq5vr((void *)NULL, cx, NULL, t49, t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t54 = gm_l0;
                            void * t55 = gm_l0;
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                            uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)2ULL), &r57);
                            if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 146, 21);
                            uint64_t t59 = r57;
                            GM_ST(uint64_t, (((uint8_t *)t54) + 24), t59);
                        } else {
                            void * t60 = gm_l0;
                            gm_b0_1 t61 = gm_f_lone_cr_ktb0jvm_s8bq5vr((void *)NULL, cx, NULL, t60);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t62 = gm_l1;
                        uint8_t t63 = ((t62 == ((uint8_t)47ULL)));
                        if (!t63) {
                            goto gm_lb11;
                        }
                        void * t64 = gm_l0;
                        gm_tqs5p4n2tq19v t65 = gm_f_peek_at_74p8lkq(t64, ((uint64_t)1ULL));
                        gm_l2 = t65;
                        gm_tqs5p4n2tq19v t66 = gm_l2;
                        gm_tqs5p4n2tq19v t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67), ((uint8_t)47ULL));
                        ((uint8_t *)&t67)[1] = 1;
                        uint8_t t68 = (gm_eqb44cb3cf1n(((uint8_t *)&t66), ((uint8_t *)&t67)));
                        if (t68) {
                            void * t69 = gm_l0;
                            gm_b0_1 t70 = gm_f_line_comment_s71u8hq_s8bq5vr((void *)NULL, cx, NULL, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            gm_tqs5p4n2tq19v t71 = gm_l2;
                            gm_tqs5p4n2tq19v t72;
                            GM_ST(uint8_t, ((uint8_t *)&t72), ((uint8_t)42ULL));
                            ((uint8_t *)&t72)[1] = 1;
                            uint8_t t73 = (gm_eqb44cb3cf1n(((uint8_t *)&t71), ((uint8_t *)&t72)));
                            if (t73) {
                                void * t74 = gm_l0;
                                gm_b0_1 t75 = gm_f_block_comment_fvce7qt_s8bq5vr((void *)NULL, cx, NULL, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb11:;
                    {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 137, 9);
                }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_skip_trivia_014s7ai_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_skip_trivia_014s7ai F;
    void * gm_l0; /* lx */
    uint8_t gm_l1; /* b */
    gm_tqs5p4n2tq19v gm_l2; /* next */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l3;
    {
        for (;;) {
            void * t14 = gm_l0;
            gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
            gm_l3 = t15;
            uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t16) {
                goto gm_lb1;
            }
            uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l1 = t17;
            {
                {
                    {
                        {
                            {
                                uint8_t t18 = gm_l1;
                                uint8_t t19 = ((t18 == ((uint8_t)32ULL)));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t20 = gm_l1;
                                uint8_t t21 = ((t20 == ((uint8_t)9ULL)));
                                if (!t21) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t22 = gm_l0;
                        void * t23 = gm_l0;
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)t23) + 24));
                        uint64_t r25; bool o26 = __builtin_add_overflow(t24, ((uint64_t)1ULL), &r25);
                        if (o26) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 138, 30);
                        uint64_t t27 = r25;
                        GM_ST(uint64_t, (((uint8_t *)t22) + 24), t27);
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t28 = gm_l1;
                        uint8_t t29 = ((t28 == ((uint8_t)10ULL)));
                        if (!t29) {
                            goto gm_lb9;
                        }
                        void * t30 = gm_l0;
                        void * t31 = (void *)(((uint8_t *)t30) + 184);
                        void * t32 = gm_l0;
                        uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 24));
                        if (!((uint64_t)(t33) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 140, 38);
                        uint32_t t34 = (uint32_t)t33;
                        gm_b0_1 t35 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t31, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t36 = gm_l0;
                        void * t37 = gm_l0;
                        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 141, 17);
                        uint64_t t41 = r39;
                        GM_ST(uint64_t, (((uint8_t *)t36) + 24), t41);
                        goto gm_lb4;
                    }
gm_lb9:;
                    {
                        uint8_t t42 = gm_l1;
                        uint8_t t43 = ((t42 == ((uint8_t)13ULL)));
                        if (!t43) {
                            goto gm_lb10;
                        }
                        void * t44 = gm_l0;
                        gm_tqs5p4n2tq19v t45 = gm_f_peek_at_74p8lkq(t44, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t46;
                        GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)10ULL));
                        ((uint8_t *)&t46)[1] = 1;
                        uint8_t t47 = (gm_eqb44cb3cf1n(((uint8_t *)&t45), ((uint8_t *)&t46)));
                        if (t47) {
                            void * t48 = gm_l0;
                            void * t49 = (void *)(((uint8_t *)t48) + 184);
                            void * t50 = gm_l0;
                            uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
                            if (!((uint64_t)(t51) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcvmmksi0829pa, 145, 42);
                            uint32_t t52 = (uint32_t)t51;
                            gm_b0_1 t53 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t49, t52);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t54 = gm_l0;
                            void * t55 = gm_l0;
                            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)t55) + 24));
                            uint64_t r57; bool o58 = __builtin_add_overflow(t56, ((uint64_t)2ULL), &r57);
                            if (o58) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 146, 21);
                            uint64_t t59 = r57;
                            GM_ST(uint64_t, (((uint8_t *)t54) + 24), t59);
                        } else {
                            void * t60 = gm_l0;
                            gm_b0_1 t61 = gm_f_lone_cr_ktb0jvm_sso7d0d((void *)NULL, cx, NULL, t60);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t62 = gm_l1;
                        uint8_t t63 = ((t62 == ((uint8_t)47ULL)));
                        if (!t63) {
                            goto gm_lb11;
                        }
                        void * t64 = gm_l0;
                        gm_tqs5p4n2tq19v t65 = gm_f_peek_at_74p8lkq(t64, ((uint64_t)1ULL));
                        gm_l2 = t65;
                        gm_tqs5p4n2tq19v t66 = gm_l2;
                        gm_tqs5p4n2tq19v t67;
                        GM_ST(uint8_t, ((uint8_t *)&t67), ((uint8_t)47ULL));
                        ((uint8_t *)&t67)[1] = 1;
                        uint8_t t68 = (gm_eqb44cb3cf1n(((uint8_t *)&t66), ((uint8_t *)&t67)));
                        if (t68) {
                            void * t69 = gm_l0;
                            gm_b0_1 t70 = gm_f_line_comment_s71u8hq_sso7d0d((void *)NULL, cx, NULL, t69);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            gm_tqs5p4n2tq19v t71 = gm_l2;
                            gm_tqs5p4n2tq19v t72;
                            GM_ST(uint8_t, ((uint8_t *)&t72), ((uint8_t)42ULL));
                            ((uint8_t *)&t72)[1] = 1;
                            uint8_t t73 = (gm_eqb44cb3cf1n(((uint8_t *)&t71), ((uint8_t *)&t72)));
                            if (t73) {
                                void * t74 = gm_l0;
                                gm_b0_1 t75 = gm_f_block_comment_fvce7qt_sso7d0d((void *)NULL, cx, NULL, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb11:;
                    {
                        F.ret = GM_ZERO(gm_b0_1);
                        goto gm_fret;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcvmmksi0829pa, 137, 9);
                }
gm_lb4:;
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
extern __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_tg7cev6(void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unexpected_char_r3t8d4c F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tb31k5l794t7p gm_l2; /* c */
    gm_b16_8 gm_l3; /* message */
    uint32_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
    gm_l1 = t5;
    void * t6 = gm_l0;
    gm_tb31k5l794t7p t7 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t6));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r12; bool o13 = __builtin_add_overflow(t10, t11, &r12);
    if (o13) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 372, 5);
    uint64_t t14 = r12;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t14);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
    gm_l3 = t15;
    {
        {
            uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t17 = (t16 >= ((uint32_t)128ULL));
            if (!t17) {
                goto gm_lb2;
            }
            uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t19 = gm_f_is_unicode_space_b2m9rku(t18);
            if (!t19) {
                goto gm_lb2;
            }
            uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_t4ivgd1((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_l3 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        uint8_t t25 = (t24 >= ((uint32_t)128ULL));
        if (t25) {
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
            uint64_t t29 = gm_l1;
            void * t30 = gm_l0;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 24));
            uint64_t t32 = (uintptr_t)t29;
            uint64_t t33 = (uintptr_t)t31;
            if (t32 > t33 || t33 > (uintptr_t)t28) gm_trap_slice(t32, t33, t28, gm_srcvmmksi0829pa, 379, 13);
            uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)t29;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t27 + (uintptr_t)t29 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_tommf4j9upomc t37;
            GM_ST(uint32_t, (uint8_t *)&t37 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t35);
            GM_ST(uint32_t, ((uint8_t *)&t37 + 16), t36);
            gm_b16_8 t38 = gm_f_format_pscs6r9((void *)NULL, cx, NULL, &t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_l3 = t39;
        } else {
            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t41 = ((t40 == ((uint32_t)92ULL)));
            if (t41) {
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sd2govamr7pc4));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(75));
                gm_l3 = t42;
            } else {
                uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_l4 = t43;
                uint32_t t44 = gm_l4;
                uint8_t t45 = (((uint32_t)33ULL) <= t44);
                if (t45) {
                    uint32_t t46 = gm_l4;
                    uint8_t t47 = (t46 <= ((uint32_t)126ULL));
                    gm_l5 = t47;
                } else {
                    gm_l5 = ((uint8_t)0);
                }
                uint8_t t48 = gm_l5;
                if (t48) {
                    void * t49 = gm_l0;
                    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 8) + 8));
                    uint64_t t52 = gm_l1;
                    void * t53 = gm_l0;
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
                    uint64_t t55 = (uintptr_t)t52;
                    uint64_t t56 = (uintptr_t)t54;
                    if (t55 > t56 || t56 > (uintptr_t)t51) gm_trap_slice(t55, t56, t51, gm_srcvmmksi0829pa, 385, 59);
                    uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t52;
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t50 + (uintptr_t)t52 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                    gm_tnpifv20irnph t59;
                    GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t58);
                    gm_b16_8 t60 = gm_f_format_fuvjr35((void *)NULL, cx, NULL, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                    gm_l3 = t61;
                } else {
                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                    gm_t88rcucg1b7uk t63;
                    GM_ST(uint32_t, ((uint8_t *)&t63 + 0), t62);
                    gm_b16_8 t64 = gm_f_format_i801868((void *)NULL, cx, NULL, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                    gm_l3 = t65;
                }
            }
        }
    }
gm_lb1:;
    void * t66 = gm_l0;
    uint64_t t67 = gm_l1;
    void * t68 = gm_l0;
    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 24));
    gm_b16_8 t70 = gm_l3;
    gm_b0_1 t71 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t66, t67, t69, t70);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unexpected_char_r3t8d4c F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tb31k5l794t7p gm_l2; /* c */
    gm_b16_8 gm_l3; /* message */
    uint32_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
    gm_l1 = t5;
    void * t6 = gm_l0;
    gm_tb31k5l794t7p t7 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t6));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r12; bool o13 = __builtin_add_overflow(t10, t11, &r12);
    if (o13) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 372, 5);
    uint64_t t14 = r12;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t14);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
    gm_l3 = t15;
    {
        {
            uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t17 = (t16 >= ((uint32_t)128ULL));
            if (!t17) {
                goto gm_lb2;
            }
            uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t19 = gm_f_is_unicode_space_b2m9rku(t18);
            if (!t19) {
                goto gm_lb2;
            }
            uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_t4ivgd1_s3ehn79((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_l3 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        uint8_t t25 = (t24 >= ((uint32_t)128ULL));
        if (t25) {
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
            uint64_t t29 = gm_l1;
            void * t30 = gm_l0;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 24));
            uint64_t t32 = (uintptr_t)t29;
            uint64_t t33 = (uintptr_t)t31;
            if (t32 > t33 || t33 > (uintptr_t)t28) gm_trap_slice(t32, t33, t28, gm_srcvmmksi0829pa, 379, 13);
            uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)t29;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t27 + (uintptr_t)t29 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_tommf4j9upomc t37;
            GM_ST(uint32_t, (uint8_t *)&t37 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t35);
            GM_ST(uint32_t, ((uint8_t *)&t37 + 16), t36);
            gm_b16_8 t38 = gm_f_format_pscs6r9_s3ehn79((void *)NULL, cx, NULL, &t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_l3 = t39;
        } else {
            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t41 = ((t40 == ((uint32_t)92ULL)));
            if (t41) {
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sd2govamr7pc4));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(75));
                gm_l3 = t42;
            } else {
                uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_l4 = t43;
                uint32_t t44 = gm_l4;
                uint8_t t45 = (((uint32_t)33ULL) <= t44);
                if (t45) {
                    uint32_t t46 = gm_l4;
                    uint8_t t47 = (t46 <= ((uint32_t)126ULL));
                    gm_l5 = t47;
                } else {
                    gm_l5 = ((uint8_t)0);
                }
                uint8_t t48 = gm_l5;
                if (t48) {
                    void * t49 = gm_l0;
                    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 8) + 8));
                    uint64_t t52 = gm_l1;
                    void * t53 = gm_l0;
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
                    uint64_t t55 = (uintptr_t)t52;
                    uint64_t t56 = (uintptr_t)t54;
                    if (t55 > t56 || t56 > (uintptr_t)t51) gm_trap_slice(t55, t56, t51, gm_srcvmmksi0829pa, 385, 59);
                    uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t52;
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t50 + (uintptr_t)t52 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                    gm_tnpifv20irnph t59;
                    GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t58);
                    gm_b16_8 t60 = gm_f_format_fuvjr35_s3ehn79((void *)NULL, cx, NULL, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                    gm_l3 = t61;
                } else {
                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                    gm_t88rcucg1b7uk t63;
                    GM_ST(uint32_t, ((uint8_t *)&t63 + 0), t62);
                    gm_b16_8 t64 = gm_f_format_i801868_s3ehn79((void *)NULL, cx, NULL, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                    gm_l3 = t65;
                }
            }
        }
    }
gm_lb1:;
    void * t66 = gm_l0;
    uint64_t t67 = gm_l1;
    void * t68 = gm_l0;
    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 24));
    gm_b16_8 t70 = gm_l3;
    gm_b0_1 t71 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t66, t67, t69, t70);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unexpected_char_r3t8d4c F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tb31k5l794t7p gm_l2; /* c */
    gm_b16_8 gm_l3; /* message */
    uint32_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
    gm_l1 = t5;
    void * t6 = gm_l0;
    gm_tb31k5l794t7p t7 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t6));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r12; bool o13 = __builtin_add_overflow(t10, t11, &r12);
    if (o13) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 372, 5);
    uint64_t t14 = r12;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t14);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
    gm_l3 = t15;
    {
        {
            uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t17 = (t16 >= ((uint32_t)128ULL));
            if (!t17) {
                goto gm_lb2;
            }
            uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t19 = gm_f_is_unicode_space_b2m9rku(t18);
            if (!t19) {
                goto gm_lb2;
            }
            uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_t4ivgd1_s8bq5vr((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_l3 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        uint8_t t25 = (t24 >= ((uint32_t)128ULL));
        if (t25) {
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
            uint64_t t29 = gm_l1;
            void * t30 = gm_l0;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 24));
            uint64_t t32 = (uintptr_t)t29;
            uint64_t t33 = (uintptr_t)t31;
            if (t32 > t33 || t33 > (uintptr_t)t28) gm_trap_slice(t32, t33, t28, gm_srcvmmksi0829pa, 379, 13);
            uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)t29;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t27 + (uintptr_t)t29 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_tommf4j9upomc t37;
            GM_ST(uint32_t, (uint8_t *)&t37 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t35);
            GM_ST(uint32_t, ((uint8_t *)&t37 + 16), t36);
            gm_b16_8 t38 = gm_f_format_pscs6r9_s8bq5vr((void *)NULL, cx, NULL, &t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_l3 = t39;
        } else {
            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t41 = ((t40 == ((uint32_t)92ULL)));
            if (t41) {
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sd2govamr7pc4));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(75));
                gm_l3 = t42;
            } else {
                uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_l4 = t43;
                uint32_t t44 = gm_l4;
                uint8_t t45 = (((uint32_t)33ULL) <= t44);
                if (t45) {
                    uint32_t t46 = gm_l4;
                    uint8_t t47 = (t46 <= ((uint32_t)126ULL));
                    gm_l5 = t47;
                } else {
                    gm_l5 = ((uint8_t)0);
                }
                uint8_t t48 = gm_l5;
                if (t48) {
                    void * t49 = gm_l0;
                    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 8) + 8));
                    uint64_t t52 = gm_l1;
                    void * t53 = gm_l0;
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
                    uint64_t t55 = (uintptr_t)t52;
                    uint64_t t56 = (uintptr_t)t54;
                    if (t55 > t56 || t56 > (uintptr_t)t51) gm_trap_slice(t55, t56, t51, gm_srcvmmksi0829pa, 385, 59);
                    uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t52;
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t50 + (uintptr_t)t52 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                    gm_tnpifv20irnph t59;
                    GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t58);
                    gm_b16_8 t60 = gm_f_format_fuvjr35_s8bq5vr((void *)NULL, cx, NULL, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                    gm_l3 = t61;
                } else {
                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                    gm_t88rcucg1b7uk t63;
                    GM_ST(uint32_t, ((uint8_t *)&t63 + 0), t62);
                    gm_b16_8 t64 = gm_f_format_i801868_s8bq5vr((void *)NULL, cx, NULL, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                    gm_l3 = t65;
                }
            }
        }
    }
gm_lb1:;
    void * t66 = gm_l0;
    uint64_t t67 = gm_l1;
    void * t68 = gm_l0;
    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 24));
    gm_b16_8 t70 = gm_l3;
    gm_b0_1 t71 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t66, t67, t69, t70);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_unexpected_char_r3t8d4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unexpected_char_r3t8d4c F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_tb31k5l794t7p gm_l2; /* c */
    gm_b16_8 gm_l3; /* message */
    uint32_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 612u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l5;
    void * t4 = gm_l0;
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
    gm_l1 = t5;
    void * t6 = gm_l0;
    gm_tb31k5l794t7p t7 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t6));
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t r12; bool o13 = __builtin_add_overflow(t10, t11, &r12);
    if (o13) gm_trap("integer overflow in `+`", gm_srcvmmksi0829pa, 372, 5);
    uint64_t t14 = r12;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t14);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(0));
    gm_l3 = t15;
    {
        {
            uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t17 = (t16 >= ((uint32_t)128ULL));
            if (!t17) {
                goto gm_lb2;
            }
            uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t19 = gm_f_is_unicode_space_b2m9rku(t18);
            if (!t19) {
                goto gm_lb2;
            }
            uint32_t t20 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_t88rcucg1b7uk t21;
            GM_ST(uint32_t, ((uint8_t *)&t21 + 0), t20);
            gm_b16_8 t22 = gm_f_format_t4ivgd1_sso7d0d((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)&t22));
            gm_l3 = t23;
            goto gm_lb1;
        }
gm_lb2:;
        uint32_t t24 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
        uint8_t t25 = (t24 >= ((uint32_t)128ULL));
        if (t25) {
            void * t26 = gm_l0;
            void * t27 = GM_LD(void *, (((uint8_t *)t26) + 8));
            uint64_t t28 = GM_LD(uint64_t, ((((uint8_t *)t26) + 8) + 8));
            uint64_t t29 = gm_l1;
            void * t30 = gm_l0;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 24));
            uint64_t t32 = (uintptr_t)t29;
            uint64_t t33 = (uintptr_t)t31;
            if (t32 > t33 || t33 > (uintptr_t)t28) gm_trap_slice(t32, t33, t28, gm_srcvmmksi0829pa, 379, 13);
            uint64_t t34 = ((uintptr_t)t31) - (uintptr_t)t29;
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(((uint8_t *)t27 + (uintptr_t)t29 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(t34));
            uint32_t t36 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            gm_tommf4j9upomc t37;
            GM_ST(uint32_t, (uint8_t *)&t37 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t35);
            GM_ST(uint32_t, ((uint8_t *)&t37 + 16), t36);
            gm_b16_8 t38 = gm_f_format_pscs6r9_sso7d0d((void *)NULL, cx, NULL, &t37);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&t38));
            gm_l3 = t39;
        } else {
            uint32_t t40 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            uint8_t t41 = ((t40 == ((uint32_t)92ULL)));
            if (t41) {
                gm_b16_8 t42;
                GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sd2govamr7pc4));
                GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(75));
                gm_l3 = t42;
            } else {
                uint32_t t43 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                gm_l4 = t43;
                uint32_t t44 = gm_l4;
                uint8_t t45 = (((uint32_t)33ULL) <= t44);
                if (t45) {
                    uint32_t t46 = gm_l4;
                    uint8_t t47 = (t46 <= ((uint32_t)126ULL));
                    gm_l5 = t47;
                } else {
                    gm_l5 = ((uint8_t)0);
                }
                uint8_t t48 = gm_l5;
                if (t48) {
                    void * t49 = gm_l0;
                    void * t50 = GM_LD(void *, (((uint8_t *)t49) + 8));
                    uint64_t t51 = GM_LD(uint64_t, ((((uint8_t *)t49) + 8) + 8));
                    uint64_t t52 = gm_l1;
                    void * t53 = gm_l0;
                    uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 24));
                    uint64_t t55 = (uintptr_t)t52;
                    uint64_t t56 = (uintptr_t)t54;
                    if (t55 > t56 || t56 > (uintptr_t)t51) gm_trap_slice(t55, t56, t51, gm_srcvmmksi0829pa, 385, 59);
                    uint64_t t57 = ((uintptr_t)t54) - (uintptr_t)t52;
                    gm_b16_8 t58;
                    GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t50 + (uintptr_t)t52 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                    gm_tnpifv20irnph t59;
                    GM_ST(gm_b16_8, ((uint8_t *)&t59 + 0), t58);
                    gm_b16_8 t60 = gm_f_format_fuvjr35_sso7d0d((void *)NULL, cx, NULL, t59);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t61 = GM_LD(gm_b16_8, ((uint8_t *)&t60));
                    gm_l3 = t61;
                } else {
                    uint32_t t62 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
                    gm_t88rcucg1b7uk t63;
                    GM_ST(uint32_t, ((uint8_t *)&t63 + 0), t62);
                    gm_b16_8 t64 = gm_f_format_i801868_sso7d0d((void *)NULL, cx, NULL, t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
                    gm_l3 = t65;
                }
            }
        }
    }
gm_lb1:;
    void * t66 = gm_l0;
    uint64_t t67 = gm_l1;
    void * t68 = gm_l0;
    uint64_t t69 = GM_LD(uint64_t, (((uint8_t *)t68) + 24));
    gm_b16_8 t70 = gm_l3;
    gm_b0_1 t71 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t66, t67, t69, t70);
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
