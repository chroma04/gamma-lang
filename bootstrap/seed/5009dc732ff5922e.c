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
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_b16_8 v1; } f1; } gm_t3ujhu6qph7de;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_b16_8 a[1]; } gm_tpmdr2hmdhsqr;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; } gm_tq3m5qgvkpje8;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_t3ujhu6qph7de) == 24 && _Alignof(gm_t3ujhu6qph7de) == 8 && offsetof(gm_t3ujhu6qph7de, f0) == 0 && offsetof(gm_t3ujhu6qph7de, f1) == 8, "layout of `string!string`");
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; } gm_t6ok5tvcjc200;
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; gm_b16_8 f2; } gm_t8qqrlhb610a2;
typedef struct { gm_tk9n3vlila9qg f0; uint8_t f1; uint8_t pe[7]; } gm_ta2tdjm589013;
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { gm_tfeab279c16rr f0; uint8_t f1; uint8_t pe[7]; } gm_td6svc7gs468a;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { gm_taari1s0m51a7 f0; gm_tqs5p4n2tq19v f1; uint8_t p2[4]; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_th2lqbo77pvsc f4; gm_th2lqbo77pvsc f5; gm_th2lqbo77pvsc f6; gm_th2lqbo77pvsc f7; } gm_ti0g3bmheuq9o;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
typedef struct { gm_trqfvmjtt4sij f0; } gm_tin97tt4ud0s1;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tfeab279c16rr v1; } f1; } gm_tjdv8ltmrgtv0;
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; } gm_tl7hpf5nlilqq;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint64_t f0; gm_tk9n3vlila9qg f1; } gm_toa5kh9gm9738;
_Static_assert(sizeof(gm_tpmdr2hmdhsqr) == 16 && _Alignof(gm_tpmdr2hmdhsqr) == 8 && offsetof(gm_tpmdr2hmdhsqr, a) == 0, "layout of `[1]string`");
_Static_assert(sizeof(gm_tq3m5qgvkpje8) == 40 && _Alignof(gm_tq3m5qgvkpje8) == 8 && offsetof(gm_tq3m5qgvkpje8, f0) == 0 && offsetof(gm_tq3m5qgvkpje8, f1) == 16 && offsetof(gm_tq3m5qgvkpje8, f2) == 24, "layout of `(string, usize, string)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_th2lqbo77pvsc f2; gm_th2lqbo77pvsc f3; gm_b16_8 f4; gm_b16_8 f5; gm_th2lqbo77pvsc f6; gm_b16_8 f7; gm_b16_8 f8; } gm_ts1nru0t7g7aj;
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; gm_th2lqbo77pvsc f2; } gm_tt008mgut8glb;
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
typedef struct { gm_tin97tt4ud0s1 f0; gm_tin97tt4ud0s1 f1; } gm_t08dlk5fmn1l9;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tin97tt4ud0s1 v1; } f1; } gm_t62efos6ssciq;
_Static_assert(sizeof(gm_t6ok5tvcjc200) == 40 && _Alignof(gm_t6ok5tvcjc200) == 8 && offsetof(gm_t6ok5tvcjc200, f0) == 0 && offsetof(gm_t6ok5tvcjc200, f1) == 16, "layout of `Key`");
_Static_assert(sizeof(gm_t8qqrlhb610a2) == 56 && _Alignof(gm_t8qqrlhb610a2) == 8 && offsetof(gm_t8qqrlhb610a2, f0) == 0 && offsetof(gm_t8qqrlhb610a2, f1) == 16 && offsetof(gm_t8qqrlhb610a2, f2) == 40, "layout of `Choice`");
_Static_assert(sizeof(gm_ta2tdjm589013) == 48 && _Alignof(gm_ta2tdjm589013) == 8 && offsetof(gm_ta2tdjm589013, f0) == 0 && offsetof(gm_ta2tdjm589013, f1) == 40, "layout of `?StackItem`");
typedef struct { gm_t6ok5tvcjc200 f0; gm_b16_8 f1; } gm_tbqru6ibafrpr;
_Static_assert(sizeof(gm_td6svc7gs468a) == 56 && _Alignof(gm_td6svc7gs468a) == 8 && offsetof(gm_td6svc7gs468a, f0) == 0 && offsetof(gm_td6svc7gs468a, f1) == 48, "layout of `?ArchiveInfo`");
typedef struct { gm_t8qqrlhb610a2 f0; uint8_t f1; uint8_t pe[7]; } gm_tgi1k2malmpgi;
_Static_assert(sizeof(gm_ti0g3bmheuq9o) == 152 && _Alignof(gm_ti0g3bmheuq9o) == 8 && offsetof(gm_ti0g3bmheuq9o, f0) == 0 && offsetof(gm_ti0g3bmheuq9o, f1) == 2 && offsetof(gm_ti0g3bmheuq9o, f2) == 8 && offsetof(gm_ti0g3bmheuq9o, f3) == 32 && offsetof(gm_ti0g3bmheuq9o, f4) == 56 && offsetof(gm_ti0g3bmheuq9o, f5) == 80 && offsetof(gm_ti0g3bmheuq9o, f6) == 104 && offsetof(gm_ti0g3bmheuq9o, f7) == 128, "layout of `BuildSettings`");
typedef struct { gm_ts1nru0t7g7aj f0; uint8_t f1; uint8_t pe[7]; } gm_tie69pa8pplgc;
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
_Static_assert(sizeof(gm_tin97tt4ud0s1) == 40 && _Alignof(gm_tin97tt4ud0s1) == 8 && offsetof(gm_tin97tt4ud0s1, f0) == 0, "layout of `SourceMap`");
_Static_assert(sizeof(gm_tjdv8ltmrgtv0) == 56 && _Alignof(gm_tjdv8ltmrgtv0) == 8 && offsetof(gm_tjdv8ltmrgtv0, f0) == 0 && offsetof(gm_tjdv8ltmrgtv0, f1) == 8, "layout of `string!ArchiveInfo`");
_Static_assert(sizeof(gm_tl7hpf5nlilqq) == 56 && _Alignof(gm_tl7hpf5nlilqq) == 8 && offsetof(gm_tl7hpf5nlilqq, f0) == 0 && offsetof(gm_tl7hpf5nlilqq, f1) == 16, "layout of `Fix`");
typedef struct { gm_th2lqbo77pvsc f0; gm_th2lqbo77pvsc f1; gm_trqfvmjtt4sij f2; gm_ti0g3bmheuq9o f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; } gm_tm43kqe3e8b4a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t8qqrlhb610a2 v1; } f1; } gm_tmfqp43enl3pa;
typedef struct { gm_t6ok5tvcjc200 f0; gm_trqfvmjtt4sij f1; } gm_to54va2pes5v2;
_Static_assert(sizeof(gm_toa5kh9gm9738) == 48 && _Alignof(gm_toa5kh9gm9738) == 8 && offsetof(gm_toa5kh9gm9738, f0) == 0 && offsetof(gm_toa5kh9gm9738, f1) == 8, "layout of `(usize, LintRule)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tin97tt4ud0s1 v0; gm_b16_8 v1; gm_b16_8 v2; gm_b16_8 v3; } f1; } gm_toq2f2q4opoa3;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_ts1nru0t7g7aj) == 168 && _Alignof(gm_ts1nru0t7g7aj) == 8 && offsetof(gm_ts1nru0t7g7aj, f0) == 0 && offsetof(gm_ts1nru0t7g7aj, f1) == 16 && offsetof(gm_ts1nru0t7g7aj, f2) == 32 && offsetof(gm_ts1nru0t7g7aj, f3) == 56 && offsetof(gm_ts1nru0t7g7aj, f4) == 80 && offsetof(gm_ts1nru0t7g7aj, f5) == 96 && offsetof(gm_ts1nru0t7g7aj, f6) == 112 && offsetof(gm_ts1nru0t7g7aj, f7) == 136 && offsetof(gm_ts1nru0t7g7aj, f8) == 152, "layout of `LockedPackage`");
_Static_assert(sizeof(gm_tt008mgut8glb) == 64 && _Alignof(gm_tt008mgut8glb) == 8 && offsetof(gm_tt008mgut8glb, f0) == 0 && offsetof(gm_tt008mgut8glb, f1) == 16 && offsetof(gm_tt008mgut8glb, f2) == 40, "layout of `UrlSource`");
typedef struct { gm_t6ok5tvcjc200 f0; gm_t8qqrlhb610a2 f1; } gm_tv2l6796tk7ol;
typedef struct { gm_tin97tt4ud0s1 f0; uint8_t f1; uint8_t pe[7]; } gm_tv37d3dpt2opu;
_Static_assert(sizeof(gm_t08dlk5fmn1l9) == 80 && _Alignof(gm_t08dlk5fmn1l9) == 8 && offsetof(gm_t08dlk5fmn1l9, f0) == 0 && offsetof(gm_t08dlk5fmn1l9, f1) == 40, "layout of `(res: Resolution, lock: Lock)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_toq2f2q4opoa3 f3; } gm_t2f6hp2vik01f;
_Static_assert(sizeof(gm_t62efos6ssciq) == 48 && _Alignof(gm_t62efos6ssciq) == 8 && offsetof(gm_t62efos6ssciq, f0) == 0 && offsetof(gm_t62efos6ssciq, f1) == 8, "layout of `string!VersionReq`");
_Static_assert(sizeof(gm_tbqru6ibafrpr) == 56 && _Alignof(gm_tbqru6ibafrpr) == 8 && offsetof(gm_tbqru6ibafrpr, f0) == 0 && offsetof(gm_tbqru6ibafrpr, f1) == 40, "layout of `Owner`");
typedef struct { gm_b16_8 f0; gm_toq2f2q4opoa3 f1; gm_th2lqbo77pvsc f2; } gm_te5jk64pjl28k;
_Static_assert(sizeof(gm_tgi1k2malmpgi) == 64 && _Alignof(gm_tgi1k2malmpgi) == 8 && offsetof(gm_tgi1k2malmpgi, f0) == 0 && offsetof(gm_tgi1k2malmpgi, f1) == 56, "layout of `?Choice`");
_Static_assert(sizeof(gm_tie69pa8pplgc) == 176 && _Alignof(gm_tie69pa8pplgc) == 8 && offsetof(gm_tie69pa8pplgc, f0) == 0 && offsetof(gm_tie69pa8pplgc, f1) == 168, "layout of `?LockedPackage`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tm43kqe3e8b4a v1; } f1; } gm_tikairc198460;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tf1bjg81u0glv v0; gm_tm43kqe3e8b4a v1; } f1; } gm_tjgmtdrk88t7m;
_Static_assert(sizeof(gm_tm43kqe3e8b4a) == 320 && _Alignof(gm_tm43kqe3e8b4a) == 8 && offsetof(gm_tm43kqe3e8b4a, f0) == 0 && offsetof(gm_tm43kqe3e8b4a, f1) == 24 && offsetof(gm_tm43kqe3e8b4a, f2) == 48 && offsetof(gm_tm43kqe3e8b4a, f3) == 88 && offsetof(gm_tm43kqe3e8b4a, f4) == 240 && offsetof(gm_tm43kqe3e8b4a, f5) == 280, "layout of `Manifest`");
_Static_assert(sizeof(gm_tmfqp43enl3pa) == 64 && _Alignof(gm_tmfqp43enl3pa) == 8 && offsetof(gm_tmfqp43enl3pa, f0) == 0 && offsetof(gm_tmfqp43enl3pa, f1) == 8, "layout of `string!Choice`");
_Static_assert(sizeof(gm_to54va2pes5v2) == 80 && _Alignof(gm_to54va2pes5v2) == 8 && offsetof(gm_to54va2pes5v2, f0) == 0 && offsetof(gm_to54va2pes5v2, f1) == 40, "layout of `(key: Key, value: List(Key))`");
_Static_assert(sizeof(gm_toq2f2q4opoa3) == 48 && _Alignof(gm_toq2f2q4opoa3) == 8 && offsetof(gm_toq2f2q4opoa3, f0) == 0 && offsetof(gm_toq2f2q4opoa3, f1) == 8, "layout of `GitSpec`");
typedef struct { gm_tbqru6ibafrpr f0; uint8_t f1; uint8_t pe[7]; } gm_tqa5rsrlv432m;
typedef struct { gm_b16_8 f0; gm_tqs5p4n2tq19v f1; uint8_t p2[6]; gm_tl572d7579hns f2; gm_tnpifv20irnph f3; gm_tv37d3dpt2opu f4; gm_tin97tt4ud0s1 f5; gm_trqfvmjtt4sij f6; gm_trqfvmjtt4sij f7; gm_trqfvmjtt4sij f8; gm_trqfvmjtt4sij f9; gm_trqfvmjtt4sij f10; gm_tin97tt4ud0s1 f11; gm_trqfvmjtt4sij f12; gm_tin97tt4ud0s1 f13; gm_tin97tt4ud0s1 f14; gm_tin97tt4ud0s1 f15; gm_tin97tt4ud0s1 f16; gm_tin97tt4ud0s1 f17; uint8_t f18; uint8_t p19[7]; gm_tin97tt4ud0s1 f19; gm_trqfvmjtt4sij f20; } gm_tr6rvve20mm0t;
typedef struct { gm_t08dlk5fmn1l9 f0; uint8_t f1; uint8_t pe[7]; } gm_tuu655st500b0;
_Static_assert(sizeof(gm_tv2l6796tk7ol) == 96 && _Alignof(gm_tv2l6796tk7ol) == 8 && offsetof(gm_tv2l6796tk7ol, f0) == 0 && offsetof(gm_tv2l6796tk7ol, f1) == 40, "layout of `(key: Key, value: Choice)`");
_Static_assert(sizeof(gm_tv37d3dpt2opu) == 48 && _Alignof(gm_tv37d3dpt2opu) == 8 && offsetof(gm_tv37d3dpt2opu, f0) == 0 && offsetof(gm_tv37d3dpt2opu, f1) == 40, "layout of `?Resolution`");
_Static_assert(sizeof(gm_t2f6hp2vik01f) == 96 && _Alignof(gm_t2f6hp2vik01f) == 8 && offsetof(gm_t2f6hp2vik01f, f0) == 0 && offsetof(gm_t2f6hp2vik01f, f1) == 16 && offsetof(gm_t2f6hp2vik01f, f2) == 32 && offsetof(gm_t2f6hp2vik01f, f3) == 48, "layout of `Req`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tuu655st500b0 v1; } f1; } gm_t8a9rhgj2oa25;
_Static_assert(sizeof(gm_te5jk64pjl28k) == 88 && _Alignof(gm_te5jk64pjl28k) == 8 && offsetof(gm_te5jk64pjl28k, f0) == 0 && offsetof(gm_te5jk64pjl28k, f1) == 16 && offsetof(gm_te5jk64pjl28k, f2) == 64, "layout of `GitSource`");
_Static_assert(sizeof(gm_tikairc198460) == 328 && _Alignof(gm_tikairc198460) == 8 && offsetof(gm_tikairc198460, f0) == 0 && offsetof(gm_tikairc198460, f1) == 8, "layout of `string!Manifest`");
_Static_assert(sizeof(gm_tjgmtdrk88t7m) == 328 && _Alignof(gm_tjgmtdrk88t7m) == 8 && offsetof(gm_tjgmtdrk88t7m, f0) == 0 && offsetof(gm_tjgmtdrk88t7m, f1) == 8, "layout of `ManifestError!Manifest`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_te5jk64pjl28k v1; gm_tt008mgut8glb v2; } f1; } gm_tnlfbo6r4vlhg;
_Static_assert(sizeof(gm_tqa5rsrlv432m) == 64 && _Alignof(gm_tqa5rsrlv432m) == 8 && offsetof(gm_tqa5rsrlv432m, f0) == 0 && offsetof(gm_tqa5rsrlv432m, f1) == 56, "layout of `?Owner`");
_Static_assert(sizeof(gm_tr6rvve20mm0t) == 720 && _Alignof(gm_tr6rvve20mm0t) == 8 && offsetof(gm_tr6rvve20mm0t, f0) == 0 && offsetof(gm_tr6rvve20mm0t, f1) == 16 && offsetof(gm_tr6rvve20mm0t, f2) == 24 && offsetof(gm_tr6rvve20mm0t, f3) == 48 && offsetof(gm_tr6rvve20mm0t, f4) == 64 && offsetof(gm_tr6rvve20mm0t, f5) == 112 && offsetof(gm_tr6rvve20mm0t, f6) == 152 && offsetof(gm_tr6rvve20mm0t, f7) == 192 && offsetof(gm_tr6rvve20mm0t, f8) == 232 && offsetof(gm_tr6rvve20mm0t, f9) == 272 && offsetof(gm_tr6rvve20mm0t, f10) == 312 && offsetof(gm_tr6rvve20mm0t, f11) == 352 && offsetof(gm_tr6rvve20mm0t, f12) == 392 && offsetof(gm_tr6rvve20mm0t, f13) == 432 && offsetof(gm_tr6rvve20mm0t, f14) == 472 && offsetof(gm_tr6rvve20mm0t, f15) == 512 && offsetof(gm_tr6rvve20mm0t, f16) == 552 && offsetof(gm_tr6rvve20mm0t, f17) == 592 && offsetof(gm_tr6rvve20mm0t, f18) == 632 && offsetof(gm_tr6rvve20mm0t, f19) == 640 && offsetof(gm_tr6rvve20mm0t, f20) == 680, "layout of `Resolver`");
_Static_assert(sizeof(gm_tuu655st500b0) == 88 && _Alignof(gm_tuu655st500b0) == 8 && offsetof(gm_tuu655st500b0, f0) == 0 && offsetof(gm_tuu655st500b0, f1) == 80, "layout of `?(res: Resolution, lock: Lock)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_tnlfbo6r4vlhg f2; uint8_t f3; uint8_t pe[7]; } gm_t26avjnecktqo;
_Static_assert(sizeof(gm_t8a9rhgj2oa25) == 96 && _Alignof(gm_t8a9rhgj2oa25) == 8 && offsetof(gm_t8a9rhgj2oa25, f0) == 0 && offsetof(gm_t8a9rhgj2oa25, f1) == 8, "layout of `string!?(res: Resolution, lock: Lock)`");
_Static_assert(sizeof(gm_tnlfbo6r4vlhg) == 96 && _Alignof(gm_tnlfbo6r4vlhg) == 8 && offsetof(gm_tnlfbo6r4vlhg, f0) == 0 && offsetof(gm_tnlfbo6r4vlhg, f1) == 8, "layout of `Source`");
_Static_assert(sizeof(gm_t26avjnecktqo) == 128 && _Alignof(gm_t26avjnecktqo) == 8 && offsetof(gm_t26avjnecktqo, f0) == 0 && offsetof(gm_t26avjnecktqo, f1) == 16 && offsetof(gm_t26avjnecktqo, f2) == 24 && offsetof(gm_t26avjnecktqo, f3) == 120, "layout of `Dependency`");
struct gm_fr_add_req_klu87ju {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_t2f6hp2vik01f l2; /* req */
    gm_trqfvmjtt4sij l3; /* reqs */
    gm_t2f6hp2vik01f l7; /* q */
    gm_b0_1 ret;
};
struct gm_fr_add_scope_tlljgta {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_trqfvmjtt4sij l4; /* dirs */
    gm_b0_1 ret;
};
struct gm_fr_after_req_ti0a6un {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_t2f6hp2vik01f l2; /* req */
    gm_t8qqrlhb610a2 l3; /* c */
    gm_b0_1 ret;
};
struct gm_fr_build_lock_hmfdkj8 {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* packages */
    gm_trqfvmjtt4sij l2; /* keys */
    gm_tv2l6796tk7ol l5; /* c */
    gm_t6ok5tvcjc200 l8; /* key */
    gm_t8qqrlhb610a2 l9; /* choice */
    gm_trqfvmjtt4sij l11; /* used */
    gm_t6ok5tvcjc200 l14; /* k */
    gm_t6ok5tvcjc200 l17; /* key */
    gm_tfeab279c16rr l19; /* info */
    gm_t62efos6ssciq ret;
};
struct gm_fr_canonicalize_epo7cln {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_check_refresh_names_9ih3ok9 {
    gm_frame h;
    gm_tv2l6796tk7ol l9; /* c */
    gm_to54va2pes5v2 l15; /* c */
    gm_t2f6hp2vik01f l18; /* q */
    gm_tl572d7579hns ret;
};
struct gm_fr_clear_2dh63dp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clear_m4blb4l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clear_pirklev {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clear_qd87n65 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clear_rm1b3rc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_clear_s0loit2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_dependency_names_6m0jc80 {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_trqfvmjtt4sij l2; /* names */
    gm_trqfvmjtt4sij l3; /* keys */
    gm_t6ok5tvcjc200 l6; /* k */
    gm_trqfvmjtt4sij l7; /* out */
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_14fhq9i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_attt3ii {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_cpdaeui {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gsm9gv5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_kvf8gur_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lcqki20 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_mnej5m4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n8lsnom {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_oihj9aq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_p1sl7gg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_pkfv52g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qh01ntt {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s0g91u7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_entry_name_qnlemsm {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_trqfvmjtt4sij l3; /* deps */
    gm_trqfvmjtt4sij l4; /* reqs */
    gm_t2f6hp2vik01f l7; /* q */
    gm_b16_8 ret;
};
struct gm_fr_fn_423lmcm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_0c1hioc {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_9di2rrs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bpl33sh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_fnh5q7b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lbar0n6 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_n6eprd4 {
    gm_frame h;
    gm_tq3m5qgvkpje8 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_o83d7mn {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pc4vo4p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ro2n9te {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s20j3pl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u75ve7h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vakr6l2 {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_vuuumn8 {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_is_default_p4tis8s {
    gm_frame h;
    gm_toq2f2q4opoa3 l0; /* s */
    uint8_t ret;
};
struct gm_fr_is_file_0k0up67 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_file_tcuv9rv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_join_sb1m5es {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_key_equal_n71njnf {
    gm_frame h;
    gm_t6ok5tvcjc200 l0; /* a */
    gm_t6ok5tvcjc200 l1; /* b */
    uint8_t ret;
};
struct gm_fr_key_less_9obq0rq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_key_map_136uk7q {
    gm_frame h;
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_key_map_1tsgsbd {
    gm_frame h;
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_key_map_e8nmg3h {
    gm_frame h;
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_key_map_ihrh7ij {
    gm_frame h;
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_key_map_kjnah27 {
    gm_frame h;
    gm_tin97tt4ud0s1 ret;
};
struct gm_fr_list_0pjrgaq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_254rpp1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_2hljflu {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6rihnfn {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6vurufm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_agmtpnt {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_dc4p80b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jsujn2k {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nccb2fo {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_o444f8n {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pfs7ocg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_qeqmcmu_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vsi9vun {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_locked_entry_4693mpc {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_tin97tt4ud0s1 l2; /* old */
    gm_tie69pa8pplgc ret;
};
struct gm_fr_make_writable_6uascrq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_rnfkbb9 {
    gm_frame h;
    gm_tk9n3vlila9qg l2; /* x */
    gm_ta2tdjm589013 ret;
};
struct gm_fr_push_1htqqaf {
    gm_frame h;
    gm_ts1nru0t7g7aj l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7mbittu {
    gm_frame h;
    gm_tl7hpf5nlilqq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d61dqrj_2 {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_fp6nnvl {
    gm_frame h;
    gm_tk9n3vlila9qg l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_i535kr1 {
    gm_frame h;
    gm_tk9n3vlila9qg l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_vgb8k63 {
    gm_frame h;
    gm_t2f6hp2vik01f l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_read_manifest_u9uajvn {
    gm_frame h;
    gm_tikairc198460 ret;
};
struct gm_fr_record_dep_84vd3la {
    gm_frame h;
    gm_tqa5rsrlv432m l1; /* owner */
    gm_t6ok5tvcjc200 l2; /* key */
    gm_tbqru6ibafrpr l3; /* o */
    gm_trqfvmjtt4sij l5; /* keys */
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_cr2718s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_isbo8va {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_moan1lp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_o2oupjk_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ptf2p0d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_qn6ph56 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_relative_scope_o0gj6og {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* rels */
    gm_trqfvmjtt4sij l7; /* out */
    gm_b16_8 ret;
};
struct gm_fr_remove_tree_rp98g1s {
    gm_frame h;
    gm_ttln0d0hd70en ret;
};
struct gm_fr_req_same_h2pl2bq {
    gm_frame h;
    gm_t2f6hp2vik01f l0; /* a */
    gm_t2f6hp2vik01f l1; /* b */
    uint8_t ret;
};
struct gm_fr_resolver_ms661bf {
    gm_frame h;
    gm_tv37d3dpt2opu l3; /* old */
    gm_tr6rvve20mm0t ret;
};
struct gm_fr_run_resolver_tf2ua9j {
    gm_frame h;
    gm_tm43kqe3e8b4a l2; /* manifest */
    gm_tin97tt4ud0s1 l4; /* lock */
    gm_t8a9rhgj2oa25 ret;
};
struct gm_fr_sort_by_1kptd3j {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_sort_skeree7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_ahdikpt {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_subdir_of_gjqk3qb {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_tree_checksum_k6o2imm {
    gm_frame h;
    gm_t3ujhu6qph7de ret;
};
struct gm_fr_verify_6e92ci2 {
    gm_frame h;
    gm_tv2l6796tk7ol l3; /* c */
    gm_ts1nru0t7g7aj l6; /* l */
    gm_t6ok5tvcjc200 l9; /* key */
    gm_tfeab279c16rr l11; /* info */
    gm_ts1nru0t7g7aj l13; /* l */
    gm_tl572d7579hns ret;
};
struct gm_fr_verify_one_7v4svsf {
    gm_frame h;
    gm_t6ok5tvcjc200 l1; /* key */
    gm_trqfvmjtt4sij l6; /* s */
    gm_tl572d7579hns ret;
};
struct gm_fr_walk_59naf6k {
    gm_frame h;
    gm_tqa5rsrlv432m l4; /* owner */
    gm_tk9n3vlila9qg l8; /* s */
    gm_tk9n3vlila9qg l12; /* t */
    gm_trqfvmjtt4sij l13; /* names */
    gm_tk9n3vlila9qg l16; /* t */
    gm_trqfvmjtt4sij l17; /* deps */
    gm_t26avjnecktqo l20; /* dep */
    gm_tbqru6ibafrpr l24; /* o */
    gm_tm43kqe3e8b4a l27; /* m */
    gm_te5jk64pjl28k l28; /* g */
    gm_t6ok5tvcjc200 l29; /* key */
    gm_t8qqrlhb610a2 l30; /* choice */
    gm_tm43kqe3e8b4a l33; /* m */
    gm_tt008mgut8glb l35; /* u */
    gm_tfeab279c16rr l36; /* info */
    gm_t6ok5tvcjc200 l37; /* key */
    gm_tm43kqe3e8b4a l40; /* m */
    gm_t6ok5tvcjc200 l44; /* k */
    gm_tl572d7579hns ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_req_klu87ju(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_req_klu87ju_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_scope_tlljgta(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_scope_tlljgta_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_after_req_ti0a6un(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_after_req_ti0a6un_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_archive_info_gq6dkee(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_build_lock_hmfdkj8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_build_lock_hmfdkj8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_canonicalize_n3e3qri(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_canonicalize_n3e3qri_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_check_refresh_names_9ih3ok9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_check_refresh_names_9ih3ok9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_chmod_tree_sj4qk6r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_chmod_tree_sj4qk6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_choose_9ee155u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_choose_9ee155u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_clear_2dh63dp(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_m4blb4l(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_pirklev(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_qd87n65(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_rm1b3rc(void * a0);
inline __attribute__((aligned(4))) void gm_f_clear_s0loit2(void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dependency_names_6m0jc80(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_dependency_names_6m0jc80_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_deps_of_i4no6j9(void *gm_out, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_drop_nns2kfo(void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_14fhq9i(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_attt3ii(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cpdaeui(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gsm9gv5(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kvf8gur_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lcqki20(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mnej5m4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n8lsnom(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oihj9aq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p1sl7gg(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_pkfv52g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qh01ntt(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s0g91u7(void);
__attribute__((aligned(4))) void gm_f_ensure_archive_70kh53q(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_ensure_archive_70kh53q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_ensure_checkout_hvmsso1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_ensure_checkout_hvmsso1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_entry_name_qnlemsm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_entry_name_qnlemsm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_file_name_em7v8lv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_file_name_em7v8lv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_find_locked_83oh60j(void *gm_out, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_423lmcm(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0c1hioc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0c1hioc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fnh5q7b(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fnh5q7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lbar0n6(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lbar0n6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6eprd4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6eprd4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o83d7mn(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o83d7mn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ro2n9te(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ro2n9te_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u75ve7h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u75ve7h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vuuumn8(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vuuumn8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_get_7q4fb48(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_get_8lrr240(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_get_9fn35sd(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_get_a0eoncd(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_get_vc34oj2(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_introsort_h9phkod(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_introsort_r6p6ckl(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_default_p4tis8s(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_equal_n71njnf(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_key_equal_n71njnf_c(gm_t6ok5tvcjc200 a0, gm_t6ok5tvcjc200 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_less_9obq0rq(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_key_map_136uk7q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_136uk7q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_1tsgsbd(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_1tsgsbd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_e8nmg3h(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_e8nmg3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_ihrh7ij(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_ihrh7ij_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_kjnah27(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_key_map_kjnah27_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0pjrgaq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0pjrgaq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_254rpp1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_254rpp1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_2hljflu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_2hljflu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6rihnfn(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6rihnfn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6vurufm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6vurufm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_agmtpnt(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_agmtpnt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_dc4p80b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_dc4p80b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jsujn2k(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jsujn2k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nccb2fo(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nccb2fo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_o444f8n(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_o444f8n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vsi9vun(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vsi9vun_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_locked_entry_4693mpc(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tie69pa8pplgc gm_f_locked_entry_4693mpc_c(void * a0, gm_t6ok5tvcjc200 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_mark_used_5dtkpil_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_bch4n2l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_bch4n2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_normalize_url_faghdja(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_option_less_72r3i7m(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_parse_manifest_b61s3ln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_rnfkbb9(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1htqqaf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1htqqaf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7mbittu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7mbittu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_fp6nnvl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_fp6nnvl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_i535kr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_i535kr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgb8k63(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgb8k63_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_1jc6f83(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_1jc6f83_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_jng5s3d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_jng5s3d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_tbr9qpp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_tbr9qpp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_ui22st8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_ui22st8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_read_manifest_u9uajvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_manifest_u9uajvn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_text_g0qbj1t(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_text_g0qbj1t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_dep_84vd3la(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_record_dep_84vd3la_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cr2718s(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cr2718s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_isbo8va(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_isbo8va_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_moan1lp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_moan1lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ptf2p0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ptf2p0d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qn6ph56(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qn6ph56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_relative_scope_o0gj6og(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_relative_scope_o0gj6og_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_req_same_h2pl2bq(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_req_same_h2pl2bq_c(gm_t2f6hp2vik01f a0, gm_t2f6hp2vik01f a1);
__attribute__((aligned(4))) void gm_f_resolver_ms661bf(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tqs5p4n2tq19v a1, const void * a2, const void * a3);
__attribute__((aligned(4))) void gm_f_resolver_ms661bf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tqs5p4n2tq19v a1, const void * a2, const void * a3);
__attribute__((aligned(4))) void gm_f_run_resolver_tf2ua9j(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_run_resolver_tf2ua9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_satisfies_mlodg56(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_satisfies_mlodg56_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_scoped_checksum_c8n8p84(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_scoped_checksum_c8n8p84_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_slot_0r8ig64(void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_slot_5e9u9id(void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_slot_9ns6k3q(void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_1kptd3j(gm_b16_8 a0, gm_closure a1);
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_spec_equal_foa1umn(const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_store_for_package_347124r(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_tnpifv20irnph gm_f_store_for_package_347124r_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_strip_prefix_b4949s8(void *gm_out, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_prefix_vl3t0h4(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_strip_prefix_vl3t0h4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_subdir_of_gjqk3qb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) void gm_f_subdir_of_gjqk3qb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_verify_6e92ci2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_verify_6e92ci2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_verify_one_7v4svsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, const void * a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_verify_one_7v4svsf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, const void * a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_walk_59naf6k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) void gm_f_walk_59naf6k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4);
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b);
extern const uint8_t gm_s2j8t1jqamft8[5];
extern const uint8_t gm_s2kuocg9pm4qc[63];
extern const uint8_t gm_s41sdeqq056ae[9];
extern const uint8_t gm_s4ccl84nrk27k[55];
extern const uint8_t gm_s8ph5bt10ogvd[10];
extern const uint8_t gm_sao8o4uk8stf6[4];
extern const uint8_t gm_sb6brpqpm5qjh[21];
extern const uint8_t gm_sbdno1ojbbrbs[45];
extern const uint8_t gm_sbg03hl2obk72[10];
extern const uint8_t gm_sdbvaa960ee0f[5];
extern const uint8_t gm_se24c7hpp401n[11];
extern const uint8_t gm_shmsiqao0jnvn[42];
extern const uint8_t gm_sllgtfi45c44a[8];
extern const uint8_t gm_snqvo5bgc2fch[8];
extern const uint8_t gm_so597te7oecin[72];
extern const uint8_t gm_soajcqnnsnidh[57];
extern const uint8_t gm_soqpbc95nno1l[7];
extern const uint8_t gm_sp8uk3g6rvbme[152];
extern const uint8_t gm_spc0i9srvnmq5[6];
extern const uint8_t gm_spsjkc9sqdvl6[61];
extern const uint8_t gm_sr0hr1ep2j2vv[5];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcne58m9cqp42d[];
extern const char gm_srcpsceljs9unl1[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const gm_tmpl gm_tpl23tf2r4e24qa;
extern const gm_tmpl gm_tpl5a7qf3e2brk4;
extern const gm_tmpl gm_tplbmf4neusqbo5;
extern const gm_tmpl gm_tplbppmjhpd8ol0;
extern const gm_tmpl gm_tple7msnncsq0hr;
extern const gm_tmpl gm_tpljc7kqi31f4d2;
extern const gm_tmpl gm_tplm1fuloaqnfv4;
extern const gm_tmpl gm_tplo4cs7gli8ts2;
extern const gm_tmpl gm_tplpa4i214gb17v;
extern const gm_tmpl gm_tplqstpsk3jkk1c;
extern const gm_tmpl gm_tplsfkokuc5r1td;
extern const gm_tmpl gm_tplugm36655v1ns;
extern const gm_tmpl gm_tpluhfd3hvppdji;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq0ogca82g1f(const uint8_t *a, const uint8_t *b) {
    if (a[16] != b[16]) return false;
    return !a[16] || gm_eq0iqiubfm7e(a, b);
}
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_canonicalize_epo7cln F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_canonicalize_n3e3qri((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_canonicalize_epo7cln_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_canonicalize_epo7cln F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_f_canonicalize_n3e3qri_sso7d0d((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_clear_2dh63dp(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_2dh63dp F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_clear_m4blb4l(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_m4blb4l F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_clear_pirklev(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_pirklev F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 96)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_clear_qd87n65(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_qd87n65 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 56)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_clear_rm1b3rc(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_rm1b3rc F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_clear_s0loit2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_s0loit2 F;
    void * gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint64_t t6 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t7 = (uintptr_t)((uint64_t)0ULL);
    if (t6 > t7 || t7 > (uintptr_t)t5) gm_trap_slice(t6, t7, t5, gm_srcrgc9bkquf6nr, 155, 15);
    uint64_t t8 = ((uintptr_t)((uint64_t)0ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_14fhq9i(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_14fhq9i F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_attt3ii(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_attt3ii F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_cpdaeui(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_cpdaeui F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gsm9gv5(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gsm9gv5 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 96)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kvf8gur_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_kvf8gur_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lcqki20(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lcqki20 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_mnej5m4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_mnej5m4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n8lsnom(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n8lsnom F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 168)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_oihj9aq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_oihj9aq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p1sl7gg(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_p1sl7gg F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 96)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_pkfv52g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_pkfv52g F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qh01ntt(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qh01ntt F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s0g91u7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s0g91u7 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 80)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_fn_423lmcm(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_423lmcm F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0c1hioc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0c1hioc F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spsjkc9sqdvl6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl5a7qf3e2brk4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0c1hioc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0c1hioc F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spsjkc9sqdvl6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(60));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl5a7qf3e2brk4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9di2rrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9di2rrs F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8ph5bt10ogvd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(9));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsfkokuc5r1td), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bpl33sh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4ccl84nrk27k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqstpsk3jkk1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bpl33sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bpl33sh F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4ccl84nrk27k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(54));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqstpsk3jkk1c), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fnh5q7b(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fnh5q7b F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb6brpqpm5qjh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplugm36655v1ns), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_fnh5q7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_fnh5q7b F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sb6brpqpm5qjh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplugm36655v1ns), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lbar0n6(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lbar0n6 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shmsiqao0jnvn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tple7msnncsq0hr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lbar0n6_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lbar0n6 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_shmsiqao0jnvn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(41));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tple7msnncsq0hr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6eprd4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_n6eprd4 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg03hl2obk72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_b73b468((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tplbmf4neusqbo5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_n6eprd4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_n6eprd4 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg03hl2obk72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_b73b468_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tplbmf4neusqbo5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o83d7mn(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_o83d7mn F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so597te7oecin));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(71));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplo4cs7gli8ts2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o83d7mn_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_o83d7mn F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so597te7oecin));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(71));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplo4cs7gli8ts2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pc4vo4p F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sao8o4uk8stf6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpa4i214gb17v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pc4vo4p_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pc4vo4p F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sao8o4uk8stf6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpa4i214gb17v), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ro2n9te(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ro2n9te F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2kuocg9pm4qc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(62));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpluhfd3hvppdji), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ro2n9te_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ro2n9te F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s2kuocg9pm4qc));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(62));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpluhfd3hvppdji), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s20j3pl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soqpbc95nno1l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljc7kqi31f4d2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s20j3pl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s20j3pl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_soqpbc95nno1l));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(6));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpljc7kqi31f4d2), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u75ve7h(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u75ve7h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbdno1ojbbrbs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbppmjhpd8ol0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u75ve7h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u75ve7h F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbdno1ojbbrbs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(44));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbppmjhpd8ol0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vakr6l2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soajcqnnsnidh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplm1fuloaqnfv4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vakr6l2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vakr6l2 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_soajcqnnsnidh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplm1fuloaqnfv4), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vuuumn8(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vuuumn8 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp8uk3g6rvbme));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(151));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl23tf2r4e24qa), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vuuumn8_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_vuuumn8 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sp8uk3g6rvbme));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(151));
    gm_b16_8 t3 = gm_f_format_65ee4ra_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl23tf2r4e24qa), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_default_p4tis8s(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_default_p4tis8s F;
    GM_STACK_CHECK_SHALLOW(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_toq2f2q4opoa3 t2 = GM_LD(gm_toq2f2q4opoa3, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)&t2) + 0));
    uint8_t t4 = (uint8_t)((t3 == ((uint8_t)0ULL)));
    gm_toq2f2q4opoa3 t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)0ULL));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_0k0up67(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_0k0up67 F;
    gm_b16_8 gm_l0; /* p */
    GM_STACK_CHECK(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint8_t t3 = gm_f_is_file_tcuv9rv((void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_file_tcuv9rv(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_file_tcuv9rv F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 241, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_join_sb1m5es_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_join_sb1m5es F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_key_equal_n71njnf(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_equal_n71njnf F;
    GM_STACK_CHECK_SHALLOW(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)a0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    uint8_t t4 = (gm_eq0iqiubfm7e(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        gm_th2lqbo77pvsc t5 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)a0) + 16));
        gm_th2lqbo77pvsc t6 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)a1) + 16));
        uint8_t t7 = (gm_eq0ogca82g1f(((uint8_t *)&t5), ((uint8_t *)&t6)));
        gm_l2 = t7;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l2;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_key_less_9obq0rq(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_key_less_9obq0rq F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    void * t4 = gm_l1;
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)t4));
    uint8_t t6 = (!gm_eq0iqiubfm7e(((uint8_t *)&t3), ((uint8_t *)&t5)));
    if (t6) {
        void * t7 = gm_l0;
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
        void * t9 = gm_l1;
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)t9));
        uint8_t t11 = (uint8_t)gm_lt0iqiubfm7e(((uint8_t *)&t8), ((uint8_t *)&t10));
        F.ret = t11;
        goto gm_fret;
    }
    {
        void * t12 = gm_l0;
        void * t13 = gm_l1;
        uint8_t t14 = gm_f_option_less_72r3i7m(&(*(gm_th2lqbo77pvsc *)(((uint8_t *)t12) + 16)), &(*(gm_th2lqbo77pvsc *)(((uint8_t *)t13) + 16)));
        F.ret = t14;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_key_map_136uk7q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_136uk7q F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_254rpp1((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_136uk7q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_136uk7q F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_254rpp1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_1tsgsbd(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_1tsgsbd F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_6rihnfn((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_1tsgsbd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_1tsgsbd F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_6rihnfn_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_e8nmg3h(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_e8nmg3h F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_o444f8n((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_e8nmg3h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_e8nmg3h F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_o444f8n_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_ihrh7ij(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_ihrh7ij F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_2hljflu((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_ihrh7ij_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_ihrh7ij F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_2hljflu_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_kjnah27(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_kjnah27 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_6vurufm((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_key_map_kjnah27_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_key_map_kjnah27 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_6vurufm_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tin97tt4ud0s1 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_list_0pjrgaq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0pjrgaq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_pkfv52g();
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
inline __attribute__((aligned(4))) void gm_f_list_0pjrgaq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0pjrgaq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_pkfv52g();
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
inline __attribute__((aligned(4))) void gm_f_list_254rpp1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_254rpp1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gsm9gv5();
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
inline __attribute__((aligned(4))) void gm_f_list_254rpp1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_254rpp1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gsm9gv5();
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
inline __attribute__((aligned(4))) void gm_f_list_2hljflu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_2hljflu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s0g91u7();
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
inline __attribute__((aligned(4))) void gm_f_list_2hljflu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_2hljflu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s0g91u7();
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
inline __attribute__((aligned(4))) void gm_f_list_6rihnfn(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6rihnfn F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qh01ntt();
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
inline __attribute__((aligned(4))) void gm_f_list_6rihnfn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6rihnfn F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qh01ntt();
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
inline __attribute__((aligned(4))) void gm_f_list_6vurufm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6vurufm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_oihj9aq();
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
inline __attribute__((aligned(4))) void gm_f_list_6vurufm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6vurufm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_oihj9aq();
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
inline __attribute__((aligned(4))) void gm_f_list_agmtpnt(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_agmtpnt F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_mnej5m4();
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
inline __attribute__((aligned(4))) void gm_f_list_agmtpnt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_agmtpnt F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_mnej5m4();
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
inline __attribute__((aligned(4))) void gm_f_list_dc4p80b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_dc4p80b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_14fhq9i();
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
inline __attribute__((aligned(4))) void gm_f_list_dc4p80b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_dc4p80b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_14fhq9i();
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
inline __attribute__((aligned(4))) void gm_f_list_jsujn2k(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jsujn2k F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lcqki20();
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
inline __attribute__((aligned(4))) void gm_f_list_jsujn2k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jsujn2k F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lcqki20();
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
inline __attribute__((aligned(4))) void gm_f_list_nccb2fo(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nccb2fo F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_attt3ii();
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
inline __attribute__((aligned(4))) void gm_f_list_nccb2fo_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nccb2fo F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_attt3ii();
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
inline __attribute__((aligned(4))) void gm_f_list_o444f8n(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_o444f8n F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cpdaeui();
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
inline __attribute__((aligned(4))) void gm_f_list_o444f8n_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_o444f8n F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_cpdaeui();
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
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pfs7ocg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n8lsnom();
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
inline __attribute__((aligned(4))) void gm_f_list_pfs7ocg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pfs7ocg F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_n8lsnom();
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
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qeqmcmu_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kvf8gur_2();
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
inline __attribute__((aligned(4))) void gm_f_list_qeqmcmu_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_qeqmcmu_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kvf8gur_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vsi9vun(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vsi9vun F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p1sl7gg();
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
inline __attribute__((aligned(4))) void gm_f_list_vsi9vun_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vsi9vun F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p1sl7gg();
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
inline __attribute__((aligned(4))) void gm_f_locked_entry_4693mpc(void *gm_out, void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_locked_entry_4693mpc F;
    void * gm_l0; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 65u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = (uint8_t)(((((uint8_t *)t2) + 64))[40] != 0);
    if (t3) {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t2) + 64), 40);
    } else {
        memset(&(*(gm_tie69pa8pplgc *)gm_out), 0, sizeof (*(gm_tie69pa8pplgc *)gm_out));
        goto gm_fdone;
    }
    {
        void * t4 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_th2lqbo77pvsc t6 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)a1) + 16));
        gm_f_find_locked_83oh60j((void *)&(*(gm_tie69pa8pplgc *)gm_out), t4, t5, &t6);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_writable_6uascrq F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spc0i9srvnmq5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_chmod_tree_sj4qk6r((void *)NULL, cx, NULL, t2, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_make_writable_6uascrq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_make_writable_6uascrq F;
    gm_b16_8 gm_l0; /* root */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spc0i9srvnmq5));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_l0;
    gm_b0_1 t4 = gm_f_chmod_tree_sj4qk6r_sso7d0d((void *)NULL, cx, NULL, t2, t3);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_rnfkbb9(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_rnfkbb9 F;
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
        memset(&(*(gm_ta2tdjm589013 *)gm_out), 0, sizeof (*(gm_ta2tdjm589013 *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 40), 40);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tk9n3vlila9qg t27 = GM_LD(gm_tk9n3vlila9qg, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta2tdjm589013 *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta2tdjm589013 *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta2tdjm589013 *)gm_out) + 44, 0);
        GM_ST(gm_tk9n3vlila9qg, ((uint8_t *)&(*(gm_ta2tdjm589013 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_ta2tdjm589013 *)gm_out))[40] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1htqqaf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1htqqaf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_n8lsnom();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cr2718s((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 168), ((uint8_t *)&F.l1), 168);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 168)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1htqqaf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1htqqaf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_n8lsnom();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cr2718s_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 168), ((uint8_t *)&F.l1), 168);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 168)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7mbittu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7mbittu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_14fhq9i();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qn6ph56((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7mbittu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7mbittu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_14fhq9i();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qn6ph56_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)a1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d61dqrj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_kvf8gur_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o2oupjk_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d61dqrj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d61dqrj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_kvf8gur_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o2oupjk_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_fp6nnvl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_fp6nnvl F;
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
        gm_b16_8 t9 = gm_f_empty_slice_attt3ii();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ptf2p0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_fp6nnvl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_fp6nnvl F;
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
        gm_b16_8 t9 = gm_f_empty_slice_attt3ii();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ptf2p0d_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_i535kr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_i535kr1 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_pkfv52g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_isbo8va((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_i535kr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_i535kr1 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_pkfv52g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_isbo8va_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgb8k63(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vgb8k63 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p1sl7gg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_moan1lp((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)a1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vgb8k63_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_vgb8k63 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p1sl7gg();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_moan1lp_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)a1), 96);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 96)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cr2718s(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cr2718s F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)168ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cr2718s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cr2718s F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)168ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_isbo8va(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_isbo8va F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_isbo8va_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_isbo8va F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_moan1lp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_moan1lp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_moan1lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_moan1lp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)96ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o2oupjk_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o2oupjk_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o2oupjk_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ptf2p0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ptf2p0d F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ptf2p0d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ptf2p0d F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qn6ph56(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qn6ph56 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qn6ph56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qn6ph56 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_remove_tree_rp98g1s F;
    gm_b16_8 gm_l0; /* path */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b0_1 t3 = gm_f_make_writable_6uascrq((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_l0;
    gm_ttln0d0hd70en t5 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_tree_rp98g1s_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_remove_tree_rp98g1s F;
    gm_b16_8 gm_l0; /* path */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b0_1 t3 = gm_f_make_writable_6uascrq_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_l0;
    gm_ttln0d0hd70en t5 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_req_same_h2pl2bq(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_req_same_h2pl2bq F;
    GM_STACK_CHECK_SHALLOW(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    gm_b16_8 t2 = GM_LD(gm_b16_8, ((uint8_t *)a0));
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    uint8_t t4 = (gm_eq0iqiubfm7e(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 16));
        gm_b16_8 t6 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
        uint8_t t7 = (gm_eq0iqiubfm7e(((uint8_t *)&t5), ((uint8_t *)&t6)));
        gm_l4 = t7;
    } else {
        gm_l4 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l4;
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 32));
        gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 32));
        uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
        gm_l3 = t11;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t12 = gm_l3;
    if (t12) {
        uint8_t t13 = gm_f_spec_equal_foa1umn(&(*(gm_toq2f2q4opoa3 *)(((uint8_t *)a0) + 48)), &(*(gm_toq2f2q4opoa3 *)(((uint8_t *)a1) + 48)));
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
inline __attribute__((aligned(4))) void gm_f_sort_by_1kptd3j(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_1kptd3j F;
    gm_b16_8 gm_l0; /* s */
    gm_closure gm_l1; /* less */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = gm_l1;
    gm_f_introsort_h9phkod(t2, t3);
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
inline __attribute__((aligned(4))) void gm_f_sort_skeree7(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_skeree7 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = ((gm_closure){GM_PTR_TAG(gm_f_fn_423lmcm), NULL, cx});
    gm_f_introsort_r6p6ckl(t2, t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_starts_with_ahdikpt F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* base */
    GM_STACK_CHECK(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_th2lqbo77pvsc gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_f_strip_prefix_vl3t0h4((void *)&gm_l3, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (t7) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcne58m9cqp42d, 125, 72);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_ahdikpt_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_starts_with_ahdikpt F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* base */
    GM_STACK_CHECK(&F, 93u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_th2lqbo77pvsc gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_f_strip_prefix_vl3t0h4_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (t7) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcne58m9cqp42d, 125, 72);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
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
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_tree_checksum_k6o2imm F;
    gm_b16_8 gm_l0; /* root */
    gm_tpmdr2hmdhsqr gm_l1; /* whole */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(0));
    gm_tpmdr2hmdhsqr t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    void * t5 = (void *)((uint8_t *)&gm_l1);
    uint64_t t6 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_f_scoped_checksum_c8n8p84((void *)&(*(gm_t3ujhu6qph7de *)gm_out), (void *)NULL, cx, NULL, t4, t8);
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
inline __attribute__((aligned(4))) void gm_f_tree_checksum_k6o2imm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_tree_checksum_k6o2imm F;
    gm_b16_8 gm_l0; /* root */
    gm_tpmdr2hmdhsqr gm_l1; /* whole */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(0));
    gm_tpmdr2hmdhsqr t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    void * t5 = (void *)((uint8_t *)&gm_l1);
    uint64_t t6 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_f_scoped_checksum_c8n8p84_sso7d0d((void *)&(*(gm_t3ujhu6qph7de *)gm_out), (void *)NULL, cx, NULL, t4, t8);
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
inline bool gm_lt0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t na = GM_LD(uintptr_t, a + 8), nb = GM_LD(uintptr_t, b + 8);
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    uintptr_t m = na < nb ? na : nb;
    int c = m == 0 ? 0 : memcmp(pa, pb, m);
    return c != 0 ? c < 0 : na < nb;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_req_klu87ju(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_add_req_klu87ju F;
    void * gm_l0; /* r */
    void * gm_l4; /* reqs */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 259u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l8;
    {
        void * t7 = gm_l0;
        void * t8 = (void *)(((uint8_t *)t7) + 112);
        void * t9 = gm_f_slot_9ns6k3q(t8, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
        gm_l8 = t9;
    }
    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
    if (t10) {
        void * t11 = GM_LD(void *, ((uint8_t *)&gm_l8));
        gm_l4 = t11;
    } else {
        {
            gm_trqfvmjtt4sij t12;
            gm_f_list_vsi9vun((void *)&t12, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t12;
        }
        {
            void * t13 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t14 = gm_f_push_vgb8k63((void *)NULL, cx, NULL, t13, &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t15 = gm_l0;
            void * t16 = (void *)(((uint8_t *)t15) + 112);
            gm_b0_1 t17 = gm_f_put_ui22st8((void *)NULL, cx, NULL, t16, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t18 = gm_l0;
            gm_b0_1 t19 = gm_f_after_req_ti0a6un((void *)NULL, cx, NULL, t18, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t20 = gm_l4;
    gm_l4 = t20;
    void * t21 = gm_l4;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
    gm_l5 = t22;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t28 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t26) + (uintptr_t)t28 * 96), 96);
                        }
                        {
                            uint8_t t29 = gm_f_req_same_h2pl2bq(&(*(gm_t2f6hp2vik01f *)((uint8_t *)&F.l7)), &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
                            if (t29) {
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 264, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l6;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t31;
        }
    }
gm_lb1:;
    {
        void * t32 = gm_l4;
        gm_b0_1 t33 = gm_f_push_vgb8k63((void *)NULL, cx, NULL, t32, &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t34 = gm_l0;
        gm_b0_1 t35 = gm_f_after_req_ti0a6un((void *)NULL, cx, NULL, t34, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_req_klu87ju_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_add_req_klu87ju F;
    void * gm_l0; /* r */
    void * gm_l4; /* reqs */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 259u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l8;
    {
        void * t7 = gm_l0;
        void * t8 = (void *)(((uint8_t *)t7) + 112);
        void * t9 = gm_f_slot_9ns6k3q(t8, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
        gm_l8 = t9;
    }
    uint8_t t10 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l8)) != 0);
    if (t10) {
        void * t11 = GM_LD(void *, ((uint8_t *)&gm_l8));
        gm_l4 = t11;
    } else {
        {
            gm_trqfvmjtt4sij t12;
            gm_f_list_vsi9vun_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t12;
        }
        {
            void * t13 = (void *)((uint8_t *)&F.l3);
            gm_b0_1 t14 = gm_f_push_vgb8k63_sso7d0d((void *)NULL, cx, NULL, t13, &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t15 = gm_l0;
            void * t16 = (void *)(((uint8_t *)t15) + 112);
            gm_b0_1 t17 = gm_f_put_ui22st8_sso7d0d((void *)NULL, cx, NULL, t16, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t18 = gm_l0;
            gm_b0_1 t19 = gm_f_after_req_ti0a6un_sso7d0d((void *)NULL, cx, NULL, t18, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t20 = gm_l4;
    gm_l4 = t20;
    void * t21 = gm_l4;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
    gm_l5 = t22;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t23 = gm_l6;
            uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t25 = (t23 < t24);
            if (!t25) {
                goto gm_lb1;
            }
            {
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t28 = gm_l6;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l7), (((uint8_t *)t26) + (uintptr_t)t28 * 96), 96);
                        }
                        {
                            uint8_t t29 = gm_f_req_same_h2pl2bq(&(*(gm_t2f6hp2vik01f *)((uint8_t *)&F.l7)), &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
                            if (t29) {
                                F.ret = GM_ZERO(gm_b0_1);
                                goto gm_fret;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 264, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t30 = gm_l6;
            uint64_t t31 = (uint64_t)((uint64_t)t30 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t31;
        }
    }
gm_lb1:;
    {
        void * t32 = gm_l4;
        gm_b0_1 t33 = gm_f_push_vgb8k63_sso7d0d((void *)NULL, cx, NULL, t32, &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t34 = gm_l0;
        gm_b0_1 t35 = gm_f_after_req_ti0a6un_sso7d0d((void *)NULL, cx, NULL, t34, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_t2f6hp2vik01f *)((uint8_t *)a2)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_scope_tlljgta(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_add_scope_tlljgta F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* dir */
    void * gm_l3; /* dirs */
    GM_STACK_CHECK(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    void * gm_l5;
    {
        {
            void * t4 = gm_l0;
            void * t5 = (void *)(((uint8_t *)t4) + 512);
            void * t6 = gm_f_slot_0r8ig64(t5, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
            gm_l5 = t6;
            uint8_t t7 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l5));
            gm_l3 = t8;
            gm_b16_8 t9 = gm_l2;
            void * t10 = gm_l3;
            gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
            uint8_t t12 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t11) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t11))) + i * 16, ((uint8_t *)&t9))) { t12 = 1; break; }
            uint8_t t13 = (uint8_t)(!t12);
            if (t13) {
                void * t14 = gm_l3;
                gm_b16_8 t15 = gm_l2;
                gm_b0_1 t16 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t14, t15);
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
        gm_trqfvmjtt4sij t17;
        gm_f_list_epvducg((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t19 = gm_l2;
    gm_b0_1 t20 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 512);
        gm_b0_1 t23 = gm_f_put_tbr9qpp((void *)NULL, cx, NULL, t22, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l4)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_scope_tlljgta_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2) {
    struct gm_fr_add_scope_tlljgta F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* dir */
    void * gm_l3; /* dirs */
    GM_STACK_CHECK(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    void * gm_l5;
    {
        {
            void * t4 = gm_l0;
            void * t5 = (void *)(((uint8_t *)t4) + 512);
            void * t6 = gm_f_slot_0r8ig64(t5, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
            gm_l5 = t6;
            uint8_t t7 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = GM_LD(void *, ((uint8_t *)&gm_l5));
            gm_l3 = t8;
            gm_b16_8 t9 = gm_l2;
            void * t10 = gm_l3;
            gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)t10));
            uint8_t t12 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t11) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t11))) + i * 16, ((uint8_t *)&t9))) { t12 = 1; break; }
            uint8_t t13 = (uint8_t)(!t12);
            if (t13) {
                void * t14 = gm_l3;
                gm_b16_8 t15 = gm_l2;
                gm_b0_1 t16 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t14, t15);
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
        gm_trqfvmjtt4sij t17;
        gm_f_list_epvducg_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t19 = gm_l2;
    gm_b0_1 t20 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t21 = gm_l0;
        void * t22 = (void *)(((uint8_t *)t21) + 512);
        gm_b0_1 t23 = gm_f_put_tbr9qpp_sso7d0d((void *)NULL, cx, NULL, t22, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l4)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_after_req_ti0a6un(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_after_req_ti0a6un F;
    void * gm_l0; /* r */
    GM_STACK_CHECK(&F, 189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgi1k2malmpgi gm_l4;
    {
        void * t4 = gm_l0;
        void * t5 = (void *)(((uint8_t *)t4) + 352);
        gm_t6ok5tvcjc200 t6 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_a0eoncd((void *)&gm_l4, t5, &t6);
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l4))[56] != 0);
    if (t7) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l4), 56);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                uint8_t t8 = gm_f_is_default_p4tis8s(&(*(gm_toq2f2q4opoa3 *)(((uint8_t *)a2) + 48)));
                uint8_t t9 = (uint8_t)!t8;
                if (!t9) {
                    goto gm_lb2;
                }
            }
            {
                gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 40));
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                uint8_t t12 = gm_f_satisfies_mlodg56((void *)NULL, cx, NULL, t10, t11, &(*(gm_toq2f2q4opoa3 *)(((uint8_t *)a2) + 48)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t13 = (uint8_t)!t12;
                if (!t13) {
                    goto gm_lb2;
                }
            }
            {
                void * t14 = gm_l0;
                void * t15 = (void *)(((uint8_t *)t14) + 352);
                gm_f_drop_nns2kfo(t15, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
            }
            void * t16 = gm_l0;
            GM_ST(uint8_t, (((uint8_t *)t16) + 632), ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_after_req_ti0a6un_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_after_req_ti0a6un F;
    void * gm_l0; /* r */
    GM_STACK_CHECK(&F, 189u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgi1k2malmpgi gm_l4;
    {
        void * t4 = gm_l0;
        void * t5 = (void *)(((uint8_t *)t4) + 352);
        gm_t6ok5tvcjc200 t6 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_a0eoncd((void *)&gm_l4, t5, &t6);
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l4))[56] != 0);
    if (t7) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l4), 56);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                uint8_t t8 = gm_f_is_default_p4tis8s(&(*(gm_toq2f2q4opoa3 *)(((uint8_t *)a2) + 48)));
                uint8_t t9 = (uint8_t)!t8;
                if (!t9) {
                    goto gm_lb2;
                }
            }
            {
                gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 40));
                gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                uint8_t t12 = gm_f_satisfies_mlodg56_sso7d0d((void *)NULL, cx, NULL, t10, t11, &(*(gm_toq2f2q4opoa3 *)(((uint8_t *)a2) + 48)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t13 = (uint8_t)!t12;
                if (!t13) {
                    goto gm_lb2;
                }
            }
            {
                void * t14 = gm_l0;
                void * t15 = (void *)(((uint8_t *)t14) + 352);
                gm_f_drop_nns2kfo(t15, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
            }
            void * t16 = gm_l0;
            GM_ST(uint8_t, (((uint8_t *)t16) + 632), ((uint8_t)1));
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
__attribute__((aligned(4))) void gm_f_build_lock_hmfdkj8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_build_lock_hmfdkj8 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* checksum */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l18; /* url */
    GM_STACK_CHECK(&F, 1993u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgi1k2malmpgi gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    gm_td6svc7gs468a gm_l23;
    gm_th2lqbo77pvsc gm_l24;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_pfs7ocg((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    {
        gm_trqfvmjtt4sij t23;
        gm_f_list_qeqmcmu_2((void *)&t23, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t23;
    }
    void * t24 = gm_l0;
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 352));
    gm_l3 = t25;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l4;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t31 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t29) + (uintptr_t)t31 * 96), 96);
                        }
                        {
                            void * t32 = (void *)((uint8_t *)&F.l2);
                            gm_b0_1 t33 = gm_f_push_d61dqrj_2((void *)NULL, cx, NULL, t32, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 424, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l4;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t35;
        }
    }
gm_lb1:;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_closure t37 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_key_less_9obq0rq)), NULL, cx});
    gm_f_sort_by_1kptd3j(t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l6 = t38;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t39 = gm_l7;
            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb6;
            }
            {
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t44 = gm_l7;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)t42) + (uintptr_t)t44 * 40), 40);
                        }
                        {
                            void * t45 = gm_l0;
                            void * t46 = (void *)(((uint8_t *)t45) + 352);
                            gm_t6ok5tvcjc200 t47 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l8));
                            gm_f_get_a0eoncd((void *)&gm_l20, t46, &t47);
                        }
                        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l20))[56] != 0);
                        if (!t48) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 427, 19);
                        {
                            memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l20), 56);
                        }
                        {
                            void * t49 = gm_l0;
                            void * t50 = (void *)(((uint8_t *)t49) + 472);
                            gm_t6ok5tvcjc200 t51 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l8));
                            gm_f_get_vc34oj2((void *)&gm_l21, t50, &t51);
                        }
                        uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                        if (!t52) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 428, 21);
                        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                        gm_l10 = t53;
                        {
                            void * t54 = (void *)((uint8_t *)&F.l1);
                            void * t55 = gm_l0;
                            gm_b16_8 t56 = gm_f_entry_name_qnlemsm((void *)NULL, cx, NULL, t55, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 40));
                            gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_th2lqbo77pvsc t60;
                            memset(&t60, 0, sizeof t60);
                            gm_b16_8 t61 = gm_l10;
                            void * t62 = gm_l0;
                            gm_th2lqbo77pvsc t63 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l8) + 16));
                            gm_th2lqbo77pvsc t64 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l9) + 16));
                            gm_b16_8 t65 = gm_f_dependency_names_6m0jc80((void *)NULL, cx, NULL, t62, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ts1nru0t7g7aj t66;
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t56);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 16), t57);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t66 + 32), t63);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t66 + 56), t64);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 80), t58);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 96), t59);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t66 + 112), t60);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 136), t61);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 152), t65);
                            gm_b0_1 t67 = gm_f_push_1htqqaf((void *)NULL, cx, NULL, t54, &t66);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 426, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t68 = gm_l7;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t69;
        }
    }
gm_lb6:;
    {
        gm_trqfvmjtt4sij t70;
        gm_f_list_qeqmcmu_2((void *)&t70, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t70;
    }
    void * t71 = gm_l0;
    gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 392));
    gm_l12 = t72;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t73 = gm_l13;
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t75 = (t73 < t74);
            if (!t75) {
                goto gm_lb11;
            }
            {
                void * t76 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t78 = gm_l13;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l14), (((uint8_t *)t76) + (uintptr_t)t78 * 40), 40);
                        }
                        {
                            void * t79 = (void *)((uint8_t *)&F.l11);
                            gm_b0_1 t80 = gm_f_push_d61dqrj_2((void *)NULL, cx, NULL, t79, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l14)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 442, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t81 = gm_l13;
            uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t82;
        }
    }
gm_lb11:;
    gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_closure t84 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_key_less_9obq0rq)), NULL, cx});
    gm_f_sort_by_1kptd3j(t83, t84);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_l15 = t85;
    gm_l16 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t86 = gm_l16;
            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            uint8_t t88 = (t86 < t87);
            if (!t88) {
                goto gm_lb16;
            }
            {
                void * t89 = GM_LD(void *, ((uint8_t *)&gm_l15));
                uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint64_t t91 = gm_l16;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l17), (((uint8_t *)t89) + (uintptr_t)t91 * 40), 40);
                        }
                        {
                            gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_b16_8 t93;
                            GM_ST(void *, (uint8_t *)&t93, (void *)(gm_s2j8t1jqamft8));
                            GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(4));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l22, t92, t93);
                        }
                        uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                        if (t94) {
                            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                            gm_l18 = t95;
                        } else {
                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_l18 = t96;
                        }
                        {
                            void * t97 = gm_l0;
                            gm_b16_8 t98 = gm_l18;
                            gm_f_archive_info_gq6dkee((void *)&gm_l23, t97, t98);
                        }
                        uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l23))[48] != 0);
                        if (!t99) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 446, 17);
                        {
                            memmove(((uint8_t *)&F.l19), ((uint8_t *)&gm_l23), 48);
                        }
                        {
                            void * t100 = (void *)((uint8_t *)&F.l1);
                            void * t101 = gm_l0;
                            gm_b16_8 t102 = gm_f_entry_name_qnlemsm((void *)NULL, cx, NULL, t101, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l17)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_th2lqbo77pvsc t104;
                            memset(&t104, 0, sizeof t104);
                            gm_b16_8 t105;
                            GM_ST(void *, (uint8_t *)&t105, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(0));
                            gm_b16_8 t106;
                            GM_ST(void *, (uint8_t *)&t106, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(0));
                            gm_b16_8 t107 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 16));
                            gm_tnpifv20irnph t108;
                            GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t107);
                            gm_th2lqbo77pvsc t109 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l17) + 16));
                            gm_b16_8 t110 = gm_f_format_9di2rrs((void *)NULL, cx, NULL, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                            gm_th2lqbo77pvsc t112;
                            GM_ST(uint8_t, (uint8_t *)&t112 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t112 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t112 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t112), t111);
                            ((uint8_t *)&t112)[16] = 1;
                            void * t113 = gm_l0;
                            void * t114 = (void *)(((uint8_t *)t113) + 472);
                            gm_t6ok5tvcjc200 t115 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l17));
                            gm_f_get_vc34oj2((void *)&gm_l24, t114, &t115);
                            uint8_t t116 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                            if (!t116) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 455, 23);
                            gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                            void * t118 = gm_l0;
                            gm_b16_8 t119 = gm_f_dependency_names_6m0jc80((void *)NULL, cx, NULL, t118, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l17)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ts1nru0t7g7aj t120;
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t102);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t103);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t120 + 32), t109);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t120 + 56), t104);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 80), t105);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 96), t106);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t120 + 112), t112);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 136), t117);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 152), t119);
                            gm_b0_1 t121 = gm_f_push_1htqqaf((void *)NULL, cx, NULL, t100, &t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 444, 5);
                }
gm_lb19:;
            }
gm_lb18:;
            uint64_t t122 = gm_l16;
            uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t123;
        }
    }
gm_lb16:;
    {
        gm_trqfvmjtt4sij t124 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_tin97tt4ud0s1 t125;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t125 + 0), t124);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 0;
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t125);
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
__attribute__((aligned(4))) void gm_f_build_lock_hmfdkj8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_build_lock_hmfdkj8 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l10; /* checksum */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l18; /* url */
    GM_STACK_CHECK(&F, 1993u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tgi1k2malmpgi gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    gm_td6svc7gs468a gm_l23;
    gm_th2lqbo77pvsc gm_l24;
    {
        gm_trqfvmjtt4sij t22;
        gm_f_list_pfs7ocg_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t22;
    }
    {
        gm_trqfvmjtt4sij t23;
        gm_f_list_qeqmcmu_2_sso7d0d((void *)&t23, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t23;
    }
    void * t24 = gm_l0;
    gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t24) + 352));
    gm_l3 = t25;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t26 = gm_l4;
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t28 = (t26 < t27);
            if (!t28) {
                goto gm_lb1;
            }
            {
                void * t29 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t31 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t29) + (uintptr_t)t31 * 96), 96);
                        }
                        {
                            void * t32 = (void *)((uint8_t *)&F.l2);
                            gm_b0_1 t33 = gm_f_push_d61dqrj_2_sso7d0d((void *)NULL, cx, NULL, t32, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 424, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t34 = gm_l4;
            uint64_t t35 = (uint64_t)((uint64_t)t34 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t35;
        }
    }
gm_lb1:;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_closure t37 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_key_less_9obq0rq)), NULL, cx});
    gm_f_sort_by_1kptd3j(t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l6 = t38;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t39 = gm_l7;
            uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t41 = (t39 < t40);
            if (!t41) {
                goto gm_lb6;
            }
            {
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t44 = gm_l7;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)t42) + (uintptr_t)t44 * 40), 40);
                        }
                        {
                            void * t45 = gm_l0;
                            void * t46 = (void *)(((uint8_t *)t45) + 352);
                            gm_t6ok5tvcjc200 t47 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l8));
                            gm_f_get_a0eoncd((void *)&gm_l20, t46, &t47);
                        }
                        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l20))[56] != 0);
                        if (!t48) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 427, 19);
                        {
                            memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l20), 56);
                        }
                        {
                            void * t49 = gm_l0;
                            void * t50 = (void *)(((uint8_t *)t49) + 472);
                            gm_t6ok5tvcjc200 t51 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l8));
                            gm_f_get_vc34oj2((void *)&gm_l21, t50, &t51);
                        }
                        uint8_t t52 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                        if (!t52) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 428, 21);
                        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                        gm_l10 = t53;
                        {
                            void * t54 = (void *)((uint8_t *)&F.l1);
                            void * t55 = gm_l0;
                            gm_b16_8 t56 = gm_f_entry_name_qnlemsm_sso7d0d((void *)NULL, cx, NULL, t55, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&F.l9) + 40));
                            gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_th2lqbo77pvsc t60;
                            memset(&t60, 0, sizeof t60);
                            gm_b16_8 t61 = gm_l10;
                            void * t62 = gm_l0;
                            gm_th2lqbo77pvsc t63 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l8) + 16));
                            gm_th2lqbo77pvsc t64 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l9) + 16));
                            gm_b16_8 t65 = gm_f_dependency_names_6m0jc80_sso7d0d((void *)NULL, cx, NULL, t62, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ts1nru0t7g7aj t66;
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t56);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 16), t57);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t66 + 32), t63);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t66 + 56), t64);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 80), t58);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 96), t59);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t66 + 112), t60);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 136), t61);
                            GM_ST(gm_b16_8, ((uint8_t *)&t66 + 152), t65);
                            gm_b0_1 t67 = gm_f_push_1htqqaf_sso7d0d((void *)NULL, cx, NULL, t54, &t66);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 426, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t68 = gm_l7;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t69;
        }
    }
gm_lb6:;
    {
        gm_trqfvmjtt4sij t70;
        gm_f_list_qeqmcmu_2_sso7d0d((void *)&t70, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t70;
    }
    void * t71 = gm_l0;
    gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 392));
    gm_l12 = t72;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t73 = gm_l13;
            uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t75 = (t73 < t74);
            if (!t75) {
                goto gm_lb11;
            }
            {
                void * t76 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t78 = gm_l13;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l14), (((uint8_t *)t76) + (uintptr_t)t78 * 40), 40);
                        }
                        {
                            void * t79 = (void *)((uint8_t *)&F.l11);
                            gm_b0_1 t80 = gm_f_push_d61dqrj_2_sso7d0d((void *)NULL, cx, NULL, t79, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l14)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 442, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t81 = gm_l13;
            uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
            gm_l13 = t82;
        }
    }
gm_lb11:;
    gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_closure t84 = ((gm_closure){GM_PTR_TAG(((void *)gm_f_key_less_9obq0rq)), NULL, cx});
    gm_f_sort_by_1kptd3j(t83, t84);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    gm_l15 = t85;
    gm_l16 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t86 = gm_l16;
            uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            uint8_t t88 = (t86 < t87);
            if (!t88) {
                goto gm_lb16;
            }
            {
                void * t89 = GM_LD(void *, ((uint8_t *)&gm_l15));
                uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint64_t t91 = gm_l16;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l17), (((uint8_t *)t89) + (uintptr_t)t91 * 40), 40);
                        }
                        {
                            gm_b16_8 t92 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_b16_8 t93;
                            GM_ST(void *, (uint8_t *)&t93, (void *)(gm_s2j8t1jqamft8));
                            GM_ST(uintptr_t, (uint8_t *)&t93 + 8, (uintptr_t)(4));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l22, t92, t93);
                        }
                        uint8_t t94 = (uint8_t)((((uint8_t *)&gm_l22))[16] != 0);
                        if (t94) {
                            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l22));
                            gm_l18 = t95;
                        } else {
                            gm_b16_8 t96 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_l18 = t96;
                        }
                        {
                            void * t97 = gm_l0;
                            gm_b16_8 t98 = gm_l18;
                            gm_f_archive_info_gq6dkee((void *)&gm_l23, t97, t98);
                        }
                        uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l23))[48] != 0);
                        if (!t99) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 446, 17);
                        {
                            memmove(((uint8_t *)&F.l19), ((uint8_t *)&gm_l23), 48);
                        }
                        {
                            void * t100 = (void *)((uint8_t *)&F.l1);
                            void * t101 = gm_l0;
                            gm_b16_8 t102 = gm_f_entry_name_qnlemsm_sso7d0d((void *)NULL, cx, NULL, t101, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l17)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_th2lqbo77pvsc t104;
                            memset(&t104, 0, sizeof t104);
                            gm_b16_8 t105;
                            GM_ST(void *, (uint8_t *)&t105, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t105 + 8, (uintptr_t)(0));
                            gm_b16_8 t106;
                            GM_ST(void *, (uint8_t *)&t106, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t106 + 8, (uintptr_t)(0));
                            gm_b16_8 t107 = GM_LD(gm_b16_8, (((uint8_t *)&F.l19) + 16));
                            gm_tnpifv20irnph t108;
                            GM_ST(gm_b16_8, ((uint8_t *)&t108 + 0), t107);
                            gm_th2lqbo77pvsc t109 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l17) + 16));
                            gm_b16_8 t110 = gm_f_format_9di2rrs_sso7d0d((void *)NULL, cx, NULL, t108);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                            gm_th2lqbo77pvsc t112;
                            GM_ST(uint8_t, (uint8_t *)&t112 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t112 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t112 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t112), t111);
                            ((uint8_t *)&t112)[16] = 1;
                            void * t113 = gm_l0;
                            void * t114 = (void *)(((uint8_t *)t113) + 472);
                            gm_t6ok5tvcjc200 t115 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l17));
                            gm_f_get_vc34oj2((void *)&gm_l24, t114, &t115);
                            uint8_t t116 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                            if (!t116) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 455, 23);
                            gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                            void * t118 = gm_l0;
                            gm_b16_8 t119 = gm_f_dependency_names_6m0jc80_sso7d0d((void *)NULL, cx, NULL, t118, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l17)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ts1nru0t7g7aj t120;
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t102);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t103);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t120 + 32), t109);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t120 + 56), t104);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 80), t105);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 96), t106);
                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t120 + 112), t112);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 136), t117);
                            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 152), t119);
                            gm_b0_1 t121 = gm_f_push_1htqqaf_sso7d0d((void *)NULL, cx, NULL, t100, &t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb19;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 444, 5);
                }
gm_lb19:;
            }
gm_lb18:;
            uint64_t t122 = gm_l16;
            uint64_t t123 = (uint64_t)((uint64_t)t122 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t123;
        }
    }
gm_lb16:;
    {
        gm_trqfvmjtt4sij t124 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1));
        gm_tin97tt4ud0s1 t125;
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t125 + 0), t124);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out))[0] = 0;
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_t62efos6ssciq *)gm_out) + 8), t125);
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
__attribute__((aligned(4))) void gm_f_check_refresh_names_9ih3ok9(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_refresh_names_9ih3ok9 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* n */
    gm_b16_8 gm_l2; /* names */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* n */
    uint8_t gm_l6; /* known */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* u */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    GM_STACK_CHECK(&F, 829u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t30 = gm_l0;
    {
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 24) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)2ULL));
            if (!t32) {
                goto gm_lb2;
            }
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((((uint8_t *)t30) + 24) + 8));
            gm_l1 = t33;
            gm_b16_8 t34 = gm_l1;
            gm_l2 = t34;
            goto gm_lb1;
        }
gm_lb2:;
        {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 225, 14);
    }
gm_lb1:;
    gm_b16_8 t35 = gm_l2;
    gm_l3 = t35;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t36 = gm_l4;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb4;
            }
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t41 = gm_l4;
                {
                    {
                        gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                        gm_l5 = t42;
                        gm_l6 = ((uint8_t)0);
                        void * t43 = gm_l0;
                        gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)t43) + 352));
                        gm_l7 = t44;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t45 = gm_l8;
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t47 = (t45 < t46);
                                if (!t47) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t50 = gm_l8;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l9), (((uint8_t *)t48) + (uintptr_t)t50 * 96), 96);
                                            }
                                            {
                                                void * t51 = gm_l0;
                                                gm_b16_8 t52 = gm_f_entry_name_qnlemsm((void *)NULL, cx, NULL, t51, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l9)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t53 = gm_l5;
                                                uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                                                if (t54) {
                                                    gm_l6 = ((uint8_t)1);
                                                }
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 231, 9);
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                uint64_t t55 = gm_l8;
                                uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
                                gm_l8 = t56;
                            }
                        }
gm_lb9:;
                        void * t57 = gm_l0;
                        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t57) + 272));
                        gm_l10 = t58;
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t59 = gm_l11;
                                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t61 = (t59 < t60);
                                if (!t61) {
                                    goto gm_lb14;
                                }
                                {
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t64 = gm_l11;
                                    {
                                        {
                                            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)t62) + (uintptr_t)t64 * 16));
                                            gm_l12 = t65;
                                            gm_b16_8 t66 = gm_l12;
                                            gm_b16_8 t67 = gm_l5;
                                            uint8_t t68 = (gm_eq0iqiubfm7e(((uint8_t *)&t66), ((uint8_t *)&t67)));
                                            if (t68) {
                                                gm_l6 = ((uint8_t)1);
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 234, 9);
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                uint64_t t69 = gm_l11;
                                uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                gm_l11 = t70;
                            }
                        }
gm_lb14:;
                        void * t71 = gm_l0;
                        gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 112));
                        gm_l13 = t72;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t73 = gm_l14;
                                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t75 = (t73 < t74);
                                if (!t75) {
                                    goto gm_lb19;
                                }
                                {
                                    void * t76 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t78 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t76) + (uintptr_t)t78 * 80), 80);
                                            gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)&F.l15) + 40));
                                            gm_l16 = t79;
                                            gm_l17 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t80 = gm_l17;
                                                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t82 = (t80 < t81);
                                                    if (!t82) {
                                                        goto gm_lb24;
                                                    }
                                                    {
                                                        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t85 = gm_l17;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l18), (((uint8_t *)t83) + (uintptr_t)t85 * 96), 96);
                                                                gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l18) + 16));
                                                                gm_b16_8 t87 = gm_l5;
                                                                uint8_t t88 = (gm_eq0iqiubfm7e(((uint8_t *)&t86), ((uint8_t *)&t87)));
                                                                if (t88) {
                                                                    gm_l6 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb27;
                                                            }
gm_lb28:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 238, 13);
                                                        }
gm_lb27:;
                                                    }
gm_lb26:;
                                                    uint64_t t89 = gm_l17;
                                                    uint64_t t90 = (uint64_t)((uint64_t)t89 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l17 = t90;
                                                }
                                            }
gm_lb24:;
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 237, 9);
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                uint64_t t91 = gm_l14;
                                uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t92;
                            }
                        }
gm_lb19:;
                        uint8_t t93 = gm_l6;
                        uint8_t t94 = (uint8_t)!t93;
                        if (t94) {
                            gm_b16_8 t95 = gm_l5;
                            gm_tnpifv20irnph t96;
                            GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
                            gm_b16_8 t97 = gm_f_format_u75ve7h((void *)NULL, cx, NULL, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t98);
                            goto gm_fdone;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 229, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t99 = gm_l4;
            uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t100;
        }
    }
gm_lb4:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_check_refresh_names_9ih3ok9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_check_refresh_names_9ih3ok9 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* n */
    gm_b16_8 gm_l2; /* names */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* n */
    uint8_t gm_l6; /* known */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* u */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    GM_STACK_CHECK(&F, 829u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t30 = gm_l0;
    {
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 24) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)2ULL));
            if (!t32) {
                goto gm_lb2;
            }
            gm_b16_8 t33 = GM_LD(gm_b16_8, ((((uint8_t *)t30) + 24) + 8));
            gm_l1 = t33;
            gm_b16_8 t34 = gm_l1;
            gm_l2 = t34;
            goto gm_lb1;
        }
gm_lb2:;
        {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 225, 14);
    }
gm_lb1:;
    gm_b16_8 t35 = gm_l2;
    gm_l3 = t35;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t36 = gm_l4;
            uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t38 = (t36 < t37);
            if (!t38) {
                goto gm_lb4;
            }
            {
                void * t39 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t41 = gm_l4;
                {
                    {
                        gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)t39) + (uintptr_t)t41 * 16));
                        gm_l5 = t42;
                        gm_l6 = ((uint8_t)0);
                        void * t43 = gm_l0;
                        gm_b16_8 t44 = GM_LD(gm_b16_8, (((uint8_t *)t43) + 352));
                        gm_l7 = t44;
                        gm_l8 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t45 = gm_l8;
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                uint8_t t47 = (t45 < t46);
                                if (!t47) {
                                    goto gm_lb9;
                                }
                                {
                                    void * t48 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                    uint64_t t50 = gm_l8;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l9), (((uint8_t *)t48) + (uintptr_t)t50 * 96), 96);
                                            }
                                            {
                                                void * t51 = gm_l0;
                                                gm_b16_8 t52 = gm_f_entry_name_qnlemsm_sso7d0d((void *)NULL, cx, NULL, t51, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l9)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t53 = gm_l5;
                                                uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                                                if (t54) {
                                                    gm_l6 = ((uint8_t)1);
                                                }
                                            }
                                            goto gm_lb12;
                                        }
gm_lb13:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 231, 9);
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                uint64_t t55 = gm_l8;
                                uint64_t t56 = (uint64_t)((uint64_t)t55 + (uint64_t)((uint64_t)1ULL));
                                gm_l8 = t56;
                            }
                        }
gm_lb9:;
                        void * t57 = gm_l0;
                        gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)t57) + 272));
                        gm_l10 = t58;
                        gm_l11 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t59 = gm_l11;
                                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                uint8_t t61 = (t59 < t60);
                                if (!t61) {
                                    goto gm_lb14;
                                }
                                {
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t64 = gm_l11;
                                    {
                                        {
                                            gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)t62) + (uintptr_t)t64 * 16));
                                            gm_l12 = t65;
                                            gm_b16_8 t66 = gm_l12;
                                            gm_b16_8 t67 = gm_l5;
                                            uint8_t t68 = (gm_eq0iqiubfm7e(((uint8_t *)&t66), ((uint8_t *)&t67)));
                                            if (t68) {
                                                gm_l6 = ((uint8_t)1);
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 234, 9);
                                    }
gm_lb17:;
                                }
gm_lb16:;
                                uint64_t t69 = gm_l11;
                                uint64_t t70 = (uint64_t)((uint64_t)t69 + (uint64_t)((uint64_t)1ULL));
                                gm_l11 = t70;
                            }
                        }
gm_lb14:;
                        void * t71 = gm_l0;
                        gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t71) + 112));
                        gm_l13 = t72;
                        gm_l14 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t73 = gm_l14;
                                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint8_t t75 = (t73 < t74);
                                if (!t75) {
                                    goto gm_lb19;
                                }
                                {
                                    void * t76 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                    uint64_t t78 = gm_l14;
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l15), (((uint8_t *)t76) + (uintptr_t)t78 * 80), 80);
                                            gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)&F.l15) + 40));
                                            gm_l16 = t79;
                                            gm_l17 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t80 = gm_l17;
                                                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                    uint8_t t82 = (t80 < t81);
                                                    if (!t82) {
                                                        goto gm_lb24;
                                                    }
                                                    {
                                                        void * t83 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                                        uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                                        uint64_t t85 = gm_l17;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&F.l18), (((uint8_t *)t83) + (uintptr_t)t85 * 96), 96);
                                                                gm_b16_8 t86 = GM_LD(gm_b16_8, (((uint8_t *)&F.l18) + 16));
                                                                gm_b16_8 t87 = gm_l5;
                                                                uint8_t t88 = (gm_eq0iqiubfm7e(((uint8_t *)&t86), ((uint8_t *)&t87)));
                                                                if (t88) {
                                                                    gm_l6 = ((uint8_t)1);
                                                                }
                                                                goto gm_lb27;
                                                            }
gm_lb28:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 238, 13);
                                                        }
gm_lb27:;
                                                    }
gm_lb26:;
                                                    uint64_t t89 = gm_l17;
                                                    uint64_t t90 = (uint64_t)((uint64_t)t89 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l17 = t90;
                                                }
                                            }
gm_lb24:;
                                            goto gm_lb22;
                                        }
gm_lb23:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 237, 9);
                                    }
gm_lb22:;
                                }
gm_lb21:;
                                uint64_t t91 = gm_l14;
                                uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
                                gm_l14 = t92;
                            }
                        }
gm_lb19:;
                        uint8_t t93 = gm_l6;
                        uint8_t t94 = (uint8_t)!t93;
                        if (t94) {
                            gm_b16_8 t95 = gm_l5;
                            gm_tnpifv20irnph t96;
                            GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
                            gm_b16_8 t97 = gm_f_format_u75ve7h_sso7d0d((void *)NULL, cx, NULL, t96);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t98);
                            goto gm_fdone;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 229, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t99 = gm_l4;
            uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t100;
        }
    }
gm_lb4:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_dependency_names_6m0jc80(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_dependency_names_6m0jc80 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_b16_8 gm_l11; /* n */
    GM_STACK_CHECK(&F, 709u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqetrgo0q24b5 gm_l12;
    gm_tf1bjg81u0glv gm_l13;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_epvducg((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t16;
    }
    {
        {
            {
                void * t17 = gm_l0;
                void * t18 = (void *)(((uint8_t *)t17) + 592);
                gm_t6ok5tvcjc200 t19 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_7q4fb48((void *)&gm_l12, t18, &t19);
            }
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l12))[40] != 0);
            if (!t20) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l12), 40);
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_l4 = t21;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t22 = gm_l5;
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t24 = (t22 < t23);
                    if (!t24) {
                        goto gm_lb3;
                    }
                    {
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t27 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t25) + (uintptr_t)t27 * 40), 40);
                                }
                                {
                                    void * t28 = (void *)((uint8_t *)&F.l2);
                                    void * t29 = gm_l0;
                                    gm_b16_8 t30 = gm_f_entry_name_qnlemsm((void *)NULL, cx, NULL, t29, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l6)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t31 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t28, t30);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 404, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t32 = gm_l5;
                    uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t33;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_f_sort_skeree7(t34);
    {
        gm_trqfvmjtt4sij t35;
        gm_f_list_epvducg((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t35;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
    gm_l8 = t37;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l9;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb8;
            }
            {
                uint64_t t41 = gm_l9;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t44 = gm_l9;
                gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l13 + 0), t41);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t45);
                {
                    {
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l10 = t46;
                        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                        gm_l11 = t47;
                        {
                            {
                                uint64_t t48 = gm_l10;
                                uint8_t t49 = (t48 > ((uint64_t)0ULL));
                                if (!t49) {
                                    goto gm_lb14;
                                }
                                void * t50 = GM_LD(void *, ((uint8_t *)&F.l2));
                                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                uint64_t t52 = gm_l10;
                                uint64_t x55 = t52;
                                uint64_t r53 = (uint64_t)(x55 - ((uint64_t)1ULL)); bool o54 = r53 > x55;
                                if (o54) gm_trap("integer overflow in `-`", gm_srcpsceljs9unl1, 409, 28);
                                uint64_t t56 = r53;
                                if ((uintptr_t)t56 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t56, t51, gm_srcpsceljs9unl1, 409, 22);
                                gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)t56 * 16));
                                gm_b16_8 t58 = gm_l11;
                                uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                                if (!t59) {
                                    goto gm_lb14;
                                }
                                goto gm_lb10;
                            }
gm_lb14:;
                        }
gm_lb13:;
                        void * t60 = (void *)((uint8_t *)&F.l7);
                        gm_b16_8 t61 = gm_l11;
                        gm_b0_1 t62 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t60, t61);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 408, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t63 = gm_l9;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t64;
        }
    }
gm_lb8:;
    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
    F.ret = t66;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_dependency_names_6m0jc80_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_dependency_names_6m0jc80 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint64_t gm_l10; /* i */
    gm_b16_8 gm_l11; /* n */
    GM_STACK_CHECK(&F, 709u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqetrgo0q24b5 gm_l12;
    gm_tf1bjg81u0glv gm_l13;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_epvducg_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t16;
    }
    {
        {
            {
                void * t17 = gm_l0;
                void * t18 = (void *)(((uint8_t *)t17) + 592);
                gm_t6ok5tvcjc200 t19 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_7q4fb48((void *)&gm_l12, t18, &t19);
            }
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l12))[40] != 0);
            if (!t20) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l12), 40);
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_l4 = t21;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t22 = gm_l5;
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t24 = (t22 < t23);
                    if (!t24) {
                        goto gm_lb3;
                    }
                    {
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t27 = gm_l5;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l6), (((uint8_t *)t25) + (uintptr_t)t27 * 40), 40);
                                }
                                {
                                    void * t28 = (void *)((uint8_t *)&F.l2);
                                    void * t29 = gm_l0;
                                    gm_b16_8 t30 = gm_f_entry_name_qnlemsm_sso7d0d((void *)NULL, cx, NULL, t29, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l6)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b0_1 t31 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t28, t30);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 404, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t32 = gm_l5;
                    uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t33;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_f_sort_skeree7(t34);
    {
        gm_trqfvmjtt4sij t35;
        gm_f_list_epvducg_sso7d0d((void *)&t35, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t35;
    }
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
    gm_l8 = t37;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t38 = gm_l9;
            uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t40 = (t38 < t39);
            if (!t40) {
                goto gm_lb8;
            }
            {
                uint64_t t41 = gm_l9;
                void * t42 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t44 = gm_l9;
                gm_b16_8 t45 = GM_LD(gm_b16_8, (((uint8_t *)t42) + (uintptr_t)t44 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l13 + 0), t41);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l13 + 8), t45);
                {
                    {
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l13));
                        gm_l10 = t46;
                        gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l13) + 8));
                        gm_l11 = t47;
                        {
                            {
                                uint64_t t48 = gm_l10;
                                uint8_t t49 = (t48 > ((uint64_t)0ULL));
                                if (!t49) {
                                    goto gm_lb14;
                                }
                                void * t50 = GM_LD(void *, ((uint8_t *)&F.l2));
                                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                uint64_t t52 = gm_l10;
                                uint64_t x55 = t52;
                                uint64_t r53 = (uint64_t)(x55 - ((uint64_t)1ULL)); bool o54 = r53 > x55;
                                if (o54) gm_trap("integer overflow in `-`", gm_srcpsceljs9unl1, 409, 28);
                                uint64_t t56 = r53;
                                if ((uintptr_t)t56 >= (uintptr_t)(t51)) gm_trap_index((uintptr_t)t56, t51, gm_srcpsceljs9unl1, 409, 22);
                                gm_b16_8 t57 = GM_LD(gm_b16_8, (((uint8_t *)t50) + (uintptr_t)t56 * 16));
                                gm_b16_8 t58 = gm_l11;
                                uint8_t t59 = (gm_eq0iqiubfm7e(((uint8_t *)&t57), ((uint8_t *)&t58)));
                                if (!t59) {
                                    goto gm_lb14;
                                }
                                goto gm_lb10;
                            }
gm_lb14:;
                        }
gm_lb13:;
                        void * t60 = (void *)((uint8_t *)&F.l7);
                        gm_b16_8 t61 = gm_l11;
                        gm_b0_1 t62 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 408, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t63 = gm_l9;
            uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t64;
        }
    }
gm_lb8:;
    gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
    F.ret = t66;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_entry_name_qnlemsm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_entry_name_qnlemsm F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* n */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 597u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l8;
    gm_tqetrgo0q24b5 gm_l9;
    gm_b16_8 gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    {
        {
            {
                void * t11 = gm_l0;
                void * t12 = (void *)(((uint8_t *)t11) + 552);
                gm_t6ok5tvcjc200 t13 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_vc34oj2((void *)&gm_l8, t12, &t13);
            }
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
            if (!t14) {
                goto gm_lb2;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
            gm_l2 = t15;
            gm_b16_8 t16 = gm_l2;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_epvducg((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t17;
    }
    {
        {
            {
                void * t18 = gm_l0;
                void * t19 = (void *)(((uint8_t *)t18) + 112);
                gm_t6ok5tvcjc200 t20 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_9fn35sd((void *)&gm_l9, t19, &t20);
            }
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l9))[40] != 0);
            if (!t21) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l9), 40);
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_l5 = t22;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t23 = gm_l6;
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t25 = (t23 < t24);
                    if (!t25) {
                        goto gm_lb5;
                    }
                    {
                        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t28 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t26) + (uintptr_t)t28 * 96), 96);
                                void * t29 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                                gm_b0_1 t31 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 250, 9);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t32 = gm_l6;
                    uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t33;
                }
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_f_sort_skeree7(t34);
    void * t35 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint8_t t37 = (((uint64_t)0ULL) < t36);
    if (t37) {
        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)((uint64_t)0ULL) * 16));
        GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t38);
        ((uint8_t *)&gm_l11)[16] = 1;
    } else {
        memset(&gm_l11, 0, sizeof gm_l11);
    }
    {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l11), 24);
    }
    uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t39) {
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_l10 = t40;
    } else {
        gm_b16_8 t41;
        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_snqvo5bgc2fch));
        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(7));
        gm_l10 = t41;
    }
    gm_b16_8 t42 = gm_l10;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_entry_name_qnlemsm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_entry_name_qnlemsm F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* n */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    GM_STACK_CHECK(&F, 597u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l8;
    gm_tqetrgo0q24b5 gm_l9;
    gm_b16_8 gm_l10;
    gm_th2lqbo77pvsc gm_l11;
    gm_th2lqbo77pvsc gm_l12;
    {
        {
            {
                void * t11 = gm_l0;
                void * t12 = (void *)(((uint8_t *)t11) + 552);
                gm_t6ok5tvcjc200 t13 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_vc34oj2((void *)&gm_l8, t12, &t13);
            }
            uint8_t t14 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
            if (!t14) {
                goto gm_lb2;
            }
            gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
            gm_l2 = t15;
            gm_b16_8 t16 = gm_l2;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_epvducg_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t17;
    }
    {
        {
            {
                void * t18 = gm_l0;
                void * t19 = (void *)(((uint8_t *)t18) + 112);
                gm_t6ok5tvcjc200 t20 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_9fn35sd((void *)&gm_l9, t19, &t20);
            }
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l9))[40] != 0);
            if (!t21) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l9), 40);
            }
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_l5 = t22;
            gm_l6 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t23 = gm_l6;
                    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t25 = (t23 < t24);
                    if (!t25) {
                        goto gm_lb5;
                    }
                    {
                        void * t26 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t28 = gm_l6;
                        {
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)t26) + (uintptr_t)t28 * 96), 96);
                                void * t29 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&F.l7) + 16));
                                gm_b0_1 t31 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t29, t30);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 250, 9);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t32 = gm_l6;
                    uint64_t t33 = (uint64_t)((uint64_t)t32 + (uint64_t)((uint64_t)1ULL));
                    gm_l6 = t33;
                }
            }
gm_lb5:;
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    gm_f_sort_skeree7(t34);
    void * t35 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint8_t t37 = (((uint64_t)0ULL) < t36);
    if (t37) {
        gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)((uint64_t)0ULL) * 16));
        GM_ST(uint8_t, (uint8_t *)&gm_l11 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l11 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l11 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l11), t38);
        ((uint8_t *)&gm_l11)[16] = 1;
    } else {
        memset(&gm_l11, 0, sizeof gm_l11);
    }
    {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l11), 24);
    }
    uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
    if (t39) {
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_l10 = t40;
    } else {
        gm_b16_8 t41;
        GM_ST(void *, (uint8_t *)&t41, (void *)(gm_snqvo5bgc2fch));
        GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(7));
        gm_l10 = t41;
    }
    gm_b16_8 t42 = gm_l10;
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
extern __attribute__((aligned(4))) uint8_t gm_f_key_equal_n71njnf(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_key_equal_n71njnf_c(gm_t6ok5tvcjc200 a0, gm_t6ok5tvcjc200 a1) { return gm_f_key_equal_n71njnf(&a0, &a1); }
extern __attribute__((aligned(4))) uint8_t gm_f_key_less_9obq0rq(void * a0, void * a1);
extern __attribute__((aligned(4))) void gm_f_locked_entry_4693mpc(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tie69pa8pplgc gm_f_locked_entry_4693mpc_c(void * a0, gm_t6ok5tvcjc200 a1) { gm_tie69pa8pplgc gm_r; gm_f_locked_entry_4693mpc(&gm_r, a0, &a1); return gm_r; }
inline __attribute__((aligned(4))) void gm_f_read_manifest_u9uajvn(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_read_manifest_u9uajvn F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l2; /* text */
    gm_tf1bjg81u0glv gm_l3; /* e */
    GM_STACK_CHECK(&F, 1290u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3ujhu6qph7de gm_l4;
    gm_tm43kqe3e8b4a gm_l5;
    gm_tjgmtdrk88t7m gm_l6;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se24c7hpp401n));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t4;
    {
        gm_b16_8 t5 = gm_l1;
        gm_f_read_text_g0qbj1t((void *)&gm_l4, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t6) {
    } else {
        gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
        memset(&(*(gm_tikairc198460 *)gm_out), 0, sizeof (*(gm_tikairc198460 *)gm_out));
        ((uint8_t *)&(*(gm_tikairc198460 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 8), t7);
        goto gm_fdone;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
    gm_l2 = t8;
    {
        gm_b16_8 t9 = gm_l2;
        gm_f_parse_manifest_b61s3ln((void *)&gm_l6, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t10) {
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l6) + 8), 320);
    } else {
        {
            memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l6) + 8), 24);
        }
        {
            gm_b16_8 t11 = gm_l1;
            uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_tq3m5qgvkpje8 t14;
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t11);
            GM_ST(uint64_t, ((uint8_t *)&t14 + 16), t12);
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 24), t13);
            gm_b16_8 t15 = gm_f_format_n6eprd4((void *)NULL, cx, NULL, &t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            memset(&(*(gm_tikairc198460 *)gm_out), 0, sizeof (*(gm_tikairc198460 *)gm_out));
            ((uint8_t *)&(*(gm_tikairc198460 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 8), t16);
            goto gm_fdone;
        }
    }
    {
        gm_tm43kqe3e8b4a t17 = GM_LD(gm_tm43kqe3e8b4a, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikairc198460 *)gm_out))[0] = 0;
        GM_ST(gm_tm43kqe3e8b4a, ((uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 8), t17);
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
inline __attribute__((aligned(4))) void gm_f_read_manifest_u9uajvn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_read_manifest_u9uajvn F;
    gm_b16_8 gm_l0; /* dir */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l2; /* text */
    gm_tf1bjg81u0glv gm_l3; /* e */
    GM_STACK_CHECK(&F, 1290u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3ujhu6qph7de gm_l4;
    gm_tm43kqe3e8b4a gm_l5;
    gm_tjgmtdrk88t7m gm_l6;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se24c7hpp401n));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(10));
    gm_b16_8 t4 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t4;
    {
        gm_b16_8 t5 = gm_l1;
        gm_f_read_text_g0qbj1t_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t6) {
    } else {
        gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
        memset(&(*(gm_tikairc198460 *)gm_out), 0, sizeof (*(gm_tikairc198460 *)gm_out));
        ((uint8_t *)&(*(gm_tikairc198460 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 8), t7);
        goto gm_fdone;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
    gm_l2 = t8;
    {
        gm_b16_8 t9 = gm_l2;
        gm_f_parse_manifest_b61s3ln_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t10) {
        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l6) + 8), 320);
    } else {
        {
            memmove(((uint8_t *)&gm_l3), (((uint8_t *)&gm_l6) + 8), 24);
        }
        {
            gm_b16_8 t11 = gm_l1;
            uint64_t t12 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
            gm_tq3m5qgvkpje8 t14;
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t11);
            GM_ST(uint64_t, ((uint8_t *)&t14 + 16), t12);
            GM_ST(gm_b16_8, ((uint8_t *)&t14 + 24), t13);
            gm_b16_8 t15 = gm_f_format_n6eprd4_sso7d0d((void *)NULL, cx, NULL, &t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, ((uint8_t *)&t15));
            memset(&(*(gm_tikairc198460 *)gm_out), 0, sizeof (*(gm_tikairc198460 *)gm_out));
            ((uint8_t *)&(*(gm_tikairc198460 *)gm_out))[0] = 1;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 8), t16);
            goto gm_fdone;
        }
    }
    {
        gm_tm43kqe3e8b4a t17 = GM_LD(gm_tm43kqe3e8b4a, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tikairc198460 *)gm_out))[0] = 0;
        GM_ST(gm_tm43kqe3e8b4a, ((uint8_t *)&(*(gm_tikairc198460 *)gm_out) + 8), t17);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_record_dep_84vd3la(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_record_dep_84vd3la F;
    void * gm_l0; /* r */
    void * gm_l4; /* keys */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l6;
    uint8_t t4 = (uint8_t)((((uint8_t *)a1))[56] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)a1), 56);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                void * t5 = gm_l0;
                void * t6 = (void *)(((uint8_t *)t5) + 592);
                void * t7 = gm_f_slot_5e9u9id(t6, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l3)));
                gm_l6 = t7;
            }
            uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l6));
            gm_l4 = t9;
            {
                void * t10 = gm_l4;
                gm_b0_1 t11 = gm_f_push_d61dqrj_2((void *)NULL, cx, NULL, t10, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a2)));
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
        gm_trqfvmjtt4sij t12;
        gm_f_list_qeqmcmu_2((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t12;
    }
    {
        void * t13 = (void *)((uint8_t *)&F.l5);
        gm_b0_1 t14 = gm_f_push_d61dqrj_2((void *)NULL, cx, NULL, t13, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t15 = gm_l0;
        void * t16 = (void *)(((uint8_t *)t15) + 592);
        gm_b0_1 t17 = gm_f_put_jng5s3d((void *)NULL, cx, NULL, t16, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l3)), &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l5)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_record_dep_84vd3la_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_record_dep_84vd3la F;
    void * gm_l0; /* r */
    void * gm_l4; /* keys */
    GM_STACK_CHECK(&F, 130u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * gm_l6;
    uint8_t t4 = (uint8_t)((((uint8_t *)a1))[56] != 0);
    if (t4) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)a1), 56);
    } else {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            {
                void * t5 = gm_l0;
                void * t6 = (void *)(((uint8_t *)t5) + 592);
                void * t7 = gm_f_slot_5e9u9id(t6, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l3)));
                gm_l6 = t7;
            }
            uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l6)) != 0);
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l6));
            gm_l4 = t9;
            {
                void * t10 = gm_l4;
                gm_b0_1 t11 = gm_f_push_d61dqrj_2_sso7d0d((void *)NULL, cx, NULL, t10, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a2)));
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
        gm_trqfvmjtt4sij t12;
        gm_f_list_qeqmcmu_2_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t12;
    }
    {
        void * t13 = (void *)((uint8_t *)&F.l5);
        gm_b0_1 t14 = gm_f_push_d61dqrj_2_sso7d0d((void *)NULL, cx, NULL, t13, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t15 = gm_l0;
        void * t16 = (void *)(((uint8_t *)t15) + 592);
        gm_b0_1 t17 = gm_f_put_jng5s3d_sso7d0d((void *)NULL, cx, NULL, t16, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l3)), &(*(gm_trqfvmjtt4sij *)((uint8_t *)&F.l5)));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_relative_scope_o0gj6og(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_relative_scope_o0gj6og F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l1; /* scope */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* d */
    gm_b16_8 gm_l6; /* rel */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* rel */
    uint8_t gm_l11; /* covered */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* kept */
    GM_STACK_CHECK(&F, 984u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l15;
    gm_b16_8 gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_epvducg((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t17;
    }
    gm_b16_8 t18 = gm_l1;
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
                        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t22) + (uintptr_t)t24 * 16));
                        gm_l5 = t25;
                        {
                            gm_b16_8 t26 = gm_l5;
                            gm_b16_8 t27 = gm_l0;
                            gm_f_strip_prefix_b4949s8((void *)&gm_l15, t26, t27);
                        }
                        uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
                        if (t28) {
                            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                            gm_l6 = t29;
                        } else {
                            goto gm_lb3;
                        }
                        {
                            void * t30 = (void *)((uint8_t *)&F.l2);
                            gm_b16_8 t31 = gm_l6;
                            gm_b16_8 t32;
                            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_st3ja0nqi37bv));
                            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l17, t31, t32);
                            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                            if (t33) {
                                gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                                gm_l16 = t34;
                            } else {
                                gm_b16_8 t35 = gm_l6;
                                gm_l16 = t35;
                            }
                            gm_b16_8 t36 = gm_l16;
                            gm_b0_1 t37 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t30, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 466, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t38 = gm_l4;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t39;
        }
    }
gm_lb1:;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t41 = ((t40 == ((uint64_t)0ULL)));
    if (t41) {
        void * t42 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(0));
        gm_b0_1 t44 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t42, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_f_sort_skeree7(t45);
    {
        gm_trqfvmjtt4sij t46;
        gm_f_list_epvducg((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t46;
    }
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l8 = t47;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t48 = gm_l9;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t50 = (t48 < t49);
            if (!t50) {
                goto gm_lb6;
            }
            {
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t53 = gm_l9;
                {
                    {
                        gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)t51) + (uintptr_t)t53 * 16));
                        gm_l10 = t54;
                        gm_l11 = ((uint8_t)0);
                        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_l12 = t55;
                        gm_l13 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t56 = gm_l13;
                                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint8_t t58 = (t56 < t57);
                                if (!t58) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t61 = gm_l13;
                                    {
                                        {
                                            gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)t59) + (uintptr_t)t61 * 16));
                                            gm_l14 = t62;
                                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t64 = ((t63 == ((uint64_t)0ULL)));
                                            if (t64) {
                                                gm_l19 = ((uint8_t)1);
                                            } else {
                                                gm_b16_8 t65 = gm_l10;
                                                gm_b16_8 t66 = gm_l14;
                                                uint8_t t67 = (gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                                                gm_l19 = t67;
                                            }
                                            uint8_t t68 = gm_l19;
                                            if (t68) {
                                                gm_l18 = ((uint8_t)1);
                                            } else {
                                                gm_b16_8 t69 = gm_l10;
                                                gm_b16_8 t70 = gm_l14;
                                                gm_tnpifv20irnph t71;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t70);
                                                gm_b16_8 t72 = gm_f_format_pc4vo4p((void *)NULL, cx, NULL, t71);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                                uint8_t t74 = gm_f_starts_with_6vvt01e(t69, t73);
                                                gm_l18 = t74;
                                            }
                                            uint8_t t75 = gm_l18;
                                            if (t75) {
                                                gm_l11 = ((uint8_t)1);
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 475, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t76 = gm_l13;
                                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                                gm_l13 = t77;
                            }
                        }
gm_lb11:;
                        uint8_t t78 = gm_l11;
                        uint8_t t79 = (uint8_t)!t78;
                        if (t79) {
                            void * t80 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t81 = gm_l10;
                            gm_b0_1 t82 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t80, t81);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 473, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t83 = gm_l9;
            uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t84;
        }
    }
gm_lb6:;
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
    F.ret = t86;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_relative_scope_o0gj6og_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_relative_scope_o0gj6og F;
    gm_b16_8 gm_l0; /* root */
    gm_b16_8 gm_l1; /* scope */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_b16_8 gm_l5; /* d */
    gm_b16_8 gm_l6; /* rel */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* rel */
    uint8_t gm_l11; /* covered */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* kept */
    GM_STACK_CHECK(&F, 984u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l15;
    gm_b16_8 gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_epvducg_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t17;
    }
    gm_b16_8 t18 = gm_l1;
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
                        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t22) + (uintptr_t)t24 * 16));
                        gm_l5 = t25;
                        {
                            gm_b16_8 t26 = gm_l5;
                            gm_b16_8 t27 = gm_l0;
                            gm_f_strip_prefix_b4949s8((void *)&gm_l15, t26, t27);
                        }
                        uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l15))[16] != 0);
                        if (t28) {
                            gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l15));
                            gm_l6 = t29;
                        } else {
                            goto gm_lb3;
                        }
                        {
                            void * t30 = (void *)((uint8_t *)&F.l2);
                            gm_b16_8 t31 = gm_l6;
                            gm_b16_8 t32;
                            GM_ST(void *, (uint8_t *)&t32, (void *)(gm_st3ja0nqi37bv));
                            GM_ST(uintptr_t, (uint8_t *)&t32 + 8, (uintptr_t)(1));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l17, t31, t32);
                            uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                            if (t33) {
                                gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                                gm_l16 = t34;
                            } else {
                                gm_b16_8 t35 = gm_l6;
                                gm_l16 = t35;
                            }
                            gm_b16_8 t36 = gm_l16;
                            gm_b0_1 t37 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t30, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 466, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t38 = gm_l4;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t39;
        }
    }
gm_lb1:;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t41 = ((t40 == ((uint64_t)0ULL)));
    if (t41) {
        void * t42 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t43;
        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(0));
        gm_b0_1 t44 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t42, t43);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_f_sort_skeree7(t45);
    {
        gm_trqfvmjtt4sij t46;
        gm_f_list_epvducg_sso7d0d((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t46;
    }
    gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    gm_l8 = t47;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t48 = gm_l9;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t50 = (t48 < t49);
            if (!t50) {
                goto gm_lb6;
            }
            {
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t53 = gm_l9;
                {
                    {
                        gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)t51) + (uintptr_t)t53 * 16));
                        gm_l10 = t54;
                        gm_l11 = ((uint8_t)0);
                        gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                        gm_l12 = t55;
                        gm_l13 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t56 = gm_l13;
                                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint8_t t58 = (t56 < t57);
                                if (!t58) {
                                    goto gm_lb11;
                                }
                                {
                                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t61 = gm_l13;
                                    {
                                        {
                                            gm_b16_8 t62 = GM_LD(gm_b16_8, (((uint8_t *)t59) + (uintptr_t)t61 * 16));
                                            gm_l14 = t62;
                                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t64 = ((t63 == ((uint64_t)0ULL)));
                                            if (t64) {
                                                gm_l19 = ((uint8_t)1);
                                            } else {
                                                gm_b16_8 t65 = gm_l10;
                                                gm_b16_8 t66 = gm_l14;
                                                uint8_t t67 = (gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                                                gm_l19 = t67;
                                            }
                                            uint8_t t68 = gm_l19;
                                            if (t68) {
                                                gm_l18 = ((uint8_t)1);
                                            } else {
                                                gm_b16_8 t69 = gm_l10;
                                                gm_b16_8 t70 = gm_l14;
                                                gm_tnpifv20irnph t71;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t71 + 0), t70);
                                                gm_b16_8 t72 = gm_f_format_pc4vo4p_sso7d0d((void *)NULL, cx, NULL, t71);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                                                uint8_t t74 = gm_f_starts_with_6vvt01e(t69, t73);
                                                gm_l18 = t74;
                                            }
                                            uint8_t t75 = gm_l18;
                                            if (t75) {
                                                gm_l11 = ((uint8_t)1);
                                            }
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 475, 9);
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                uint64_t t76 = gm_l13;
                                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                                gm_l13 = t77;
                            }
                        }
gm_lb11:;
                        uint8_t t78 = gm_l11;
                        uint8_t t79 = (uint8_t)!t78;
                        if (t79) {
                            void * t80 = (void *)((uint8_t *)&F.l7);
                            gm_b16_8 t81 = gm_l10;
                            gm_b0_1 t82 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t80, t81);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 473, 5);
                }
gm_lb9:;
            }
gm_lb8:;
            uint64_t t83 = gm_l9;
            uint64_t t84 = (uint64_t)((uint64_t)t83 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t84;
        }
    }
gm_lb6:;
    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&t85));
    F.ret = t86;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_req_same_h2pl2bq(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_req_same_h2pl2bq_c(gm_t2f6hp2vik01f a0, gm_t2f6hp2vik01f a1) { return gm_f_req_same_h2pl2bq(&a0, &a1); }
inline __attribute__((aligned(4))) void gm_f_resolver_ms661bf(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tqs5p4n2tq19v a1, const void * a2, const void * a3) {
    struct gm_fr_resolver_ms661bf F;
    gm_b16_8 gm_l0; /* root */
    gm_tqs5p4n2tq19v gm_l1; /* opts */
    gm_tl572d7579hns gm_l2; /* refresh */
    GM_STACK_CHECK(&F, 804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_tqs5p4n2tq19v t3 = gm_l1;
    gm_b16_8 t4 = gm_l0;
    gm_tl572d7579hns t5 = GM_LD(gm_tl572d7579hns, ((uint8_t *)a2));
    gm_tnpifv20irnph t6 = gm_f_store_for_package_347124r((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tv37d3dpt2opu t7 = GM_LD(gm_tv37d3dpt2opu, ((uint8_t *)a3));
    gm_tin97tt4ud0s1 t8;
    gm_f_key_map_ihrh7ij((void *)&t8, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t9;
    gm_f_list_epvducg((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t10;
    gm_f_list_jsujn2k((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t11;
    gm_f_list_agmtpnt((void *)&t11, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t12;
    gm_f_list_epvducg((void *)&t12, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t13;
    gm_f_list_epvducg((void *)&t13, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t14;
    gm_f_key_map_136uk7q((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t15;
    gm_f_list_qeqmcmu_2((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t16;
    gm_f_key_map_kjnah27((void *)&t16, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t17;
    gm_f_key_map_kjnah27((void *)&t17, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t18;
    gm_f_key_map_1tsgsbd((void *)&t18, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t19;
    gm_f_key_map_kjnah27((void *)&t19, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t20;
    gm_f_key_map_e8nmg3h((void *)&t20, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t21;
    gm_f_list_dc4p80b((void *)&t21, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t22;
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t22 + 0), t21);
    gm_trqfvmjtt4sij t23;
    gm_f_list_nccb2fo((void *)&t23, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 20, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 633, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 634, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 636, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 0), t2);
    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 16), t3);
    GM_ST(gm_tl572d7579hns, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 24), t5);
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 48), t6);
    GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 64), t7);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 112), t8);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 152), t9);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 192), t10);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 232), t11);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 272), t12);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 312), t13);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 352), t14);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 392), t15);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 432), t16);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 472), t17);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 512), t18);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 552), t19);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 592), t20);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 632), ((uint8_t)0));
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 640), t22);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 680), t23);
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
inline __attribute__((aligned(4))) void gm_f_resolver_ms661bf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_tqs5p4n2tq19v a1, const void * a2, const void * a3) {
    struct gm_fr_resolver_ms661bf F;
    gm_b16_8 gm_l0; /* root */
    gm_tqs5p4n2tq19v gm_l1; /* opts */
    gm_tl572d7579hns gm_l2; /* refresh */
    GM_STACK_CHECK(&F, 804u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_tqs5p4n2tq19v t3 = gm_l1;
    gm_b16_8 t4 = gm_l0;
    gm_tl572d7579hns t5 = GM_LD(gm_tl572d7579hns, ((uint8_t *)a2));
    gm_tnpifv20irnph t6 = gm_f_store_for_package_347124r_sso7d0d((void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tv37d3dpt2opu t7 = GM_LD(gm_tv37d3dpt2opu, ((uint8_t *)a3));
    gm_tin97tt4ud0s1 t8;
    gm_f_key_map_ihrh7ij_sso7d0d((void *)&t8, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t9;
    gm_f_list_epvducg_sso7d0d((void *)&t9, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t10;
    gm_f_list_jsujn2k_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t11;
    gm_f_list_agmtpnt_sso7d0d((void *)&t11, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t12;
    gm_f_list_epvducg_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t13;
    gm_f_list_epvducg_sso7d0d((void *)&t13, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t14;
    gm_f_key_map_136uk7q_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t15;
    gm_f_list_qeqmcmu_2_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t16;
    gm_f_key_map_kjnah27_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t17;
    gm_f_key_map_kjnah27_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t18;
    gm_f_key_map_1tsgsbd_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t19;
    gm_f_key_map_kjnah27_sso7d0d((void *)&t19, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t20;
    gm_f_key_map_e8nmg3h_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t21;
    gm_f_list_dc4p80b_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tin97tt4ud0s1 t22;
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t22 + 0), t21);
    gm_trqfvmjtt4sij t23;
    gm_f_list_nccb2fo_sso7d0d((void *)&t23, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 18, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 20, 0);
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 633, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 634, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 636, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 0), t2);
    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 16), t3);
    GM_ST(gm_tl572d7579hns, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 24), t5);
    GM_ST(gm_tnpifv20irnph, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 48), t6);
    GM_ST(gm_tv37d3dpt2opu, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 64), t7);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 112), t8);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 152), t9);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 192), t10);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 232), t11);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 272), t12);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 312), t13);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 352), t14);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 392), t15);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 432), t16);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 472), t17);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 512), t18);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 552), t19);
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 592), t20);
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 632), ((uint8_t)0));
    GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 640), t22);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tr6rvve20mm0t *)gm_out) + 680), t23);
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
__attribute__((aligned(4))) void gm_f_run_resolver_tf2ua9j(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_resolver_tf2ua9j F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* root */
    gm_b16_8 gm_l3; /* name */
    GM_STACK_CHECK(&F, 1580u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l5;
    gm_tikairc198460 gm_l6;
    gm_b16_8 gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    gm_tl572d7579hns gm_l9;
    gm_tl572d7579hns gm_l10;
    gm_tl572d7579hns gm_l11;
    gm_t62efos6ssciq gm_l12;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
        gm_f_canonicalize_epo7cln((void *)&gm_l5, (void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l1 = t10;
    } else {
        void * t11 = gm_l0;
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_bpl33sh((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    {
        gm_b16_8 t16 = gm_l1;
        gm_f_read_manifest_u9uajvn((void *)&gm_l6, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t17) {
    } else {
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l6) + 8), 320);
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 352);
                gm_f_clear_pirklev(t20);
                void * t21 = gm_l0;
                void * t22 = (void *)(((uint8_t *)t21) + 392);
                gm_f_clear_s0loit2(t22);
                void * t23 = gm_l0;
                void * t24 = (void *)(((uint8_t *)t23) + 432);
                gm_f_clear_qd87n65(t24);
                void * t25 = gm_l0;
                void * t26 = (void *)(((uint8_t *)t25) + 512);
                gm_f_clear_2dh63dp(t26);
                void * t27 = gm_l0;
                void * t28 = (void *)(((uint8_t *)t27) + 552);
                gm_f_clear_qd87n65(t28);
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 592);
                gm_f_clear_m4blb4l(t30);
                {
                    void * t31 = gm_l0;
                    gm_trqfvmjtt4sij t32;
                    gm_f_list_dc4p80b((void *)&t32, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tin97tt4ud0s1 t33;
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 0), t32);
                    GM_ST(gm_tin97tt4ud0s1, (((uint8_t *)t31) + 640), t33);
                }
                void * t34 = gm_l0;
                void * t35 = (void *)(((uint8_t *)t34) + 680);
                gm_f_clear_rm1b3rc(t35);
                void * t36 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t36) + 632), ((uint8_t)0));
                uint8_t t37 = (uint8_t)((((uint8_t *)&F.l2))[16] != 0);
                if (t37) {
                    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                    gm_l3 = t38;
                } else {
                    gm_b16_8 t39 = gm_l1;
                    gm_f_file_name_em7v8lv((void *)&gm_l8, (void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
                    if (t40) {
                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                        gm_l7 = t41;
                    } else {
                        gm_b16_8 t42;
                        GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sr0hr1ep2j2vv));
                        GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(4));
                        gm_l7 = t42;
                    }
                    gm_b16_8 t43 = gm_l7;
                    gm_l3 = t43;
                }
                {
                    void * t44 = gm_l0;
                    gm_b16_8 t45 = gm_l1;
                    void * t46 = (void *)((uint8_t *)&F.l2);
                    gm_b16_8 t47 = gm_l3;
                    gm_tqa5rsrlv432m t48;
                    memset(&t48, 0, sizeof t48);
                    gm_f_walk_59naf6k((void *)&gm_l9, (void *)NULL, cx, NULL, t44, t45, t46, t47, &t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t49) {
                } else {
                    gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                    memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
                    ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t50);
                    goto gm_fdone;
                }
                void * t51 = gm_l0;
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t51) + 632));
                uint8_t t53 = (uint8_t)!t52;
                if (t53) {
                    goto gm_lb1;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t54 = gm_l0;
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t54) + 352) + 8));
            uint8_t t56 = ((t55 == ((uint64_t)0ULL)));
            if (!t56) {
                goto gm_lb5;
            }
            void * t57 = gm_l0;
            uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t57) + 392) + 8));
            uint8_t t59 = ((t58 == ((uint64_t)0ULL)));
            if (!t59) {
                goto gm_lb5;
            }
            {
                gm_tuu655st500b0 t60;
                memset(&t60, 0, sizeof t60);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 0;
                GM_ST(gm_tuu655st500b0, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t60);
                goto gm_fdone;
            }
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t61 = gm_l0;
        gm_f_verify_6e92ci2((void *)&gm_l10, (void *)NULL, cx, NULL, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t62 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t62) {
    } else {
        gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t63);
        goto gm_fdone;
    }
    {
        void * t64 = gm_l0;
        gm_f_check_refresh_names_9ih3ok9((void *)&gm_l11, (void *)NULL, cx, NULL, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t65) {
    } else {
        gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t66);
        goto gm_fdone;
    }
    {
        void * t67 = gm_l0;
        gm_f_build_lock_hmfdkj8((void *)&gm_l12, (void *)NULL, cx, NULL, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t68) {
    } else {
        gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t69);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l12) + 8), 40);
    }
    {
        void * t70 = gm_l0;
        gm_tin97tt4ud0s1 t71 = GM_LD(gm_tin97tt4ud0s1, (((uint8_t *)t70) + 640));
        gm_tin97tt4ud0s1 t72 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l4));
        gm_t08dlk5fmn1l9 t73;
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t73 + 0), t71);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t73 + 40), t72);
        gm_tuu655st500b0 t74;
        GM_ST(uint8_t, (uint8_t *)&t74 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t74 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t74 + 84, 0);
        GM_ST(gm_t08dlk5fmn1l9, ((uint8_t *)&t74), t73);
        ((uint8_t *)&t74)[80] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 0;
        GM_ST(gm_tuu655st500b0, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t74);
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
__attribute__((aligned(4))) void gm_f_run_resolver_tf2ua9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_run_resolver_tf2ua9j F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* root */
    gm_b16_8 gm_l3; /* name */
    GM_STACK_CHECK(&F, 1580u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l5;
    gm_tikairc198460 gm_l6;
    gm_b16_8 gm_l7;
    gm_th2lqbo77pvsc gm_l8;
    gm_tl572d7579hns gm_l9;
    gm_tl572d7579hns gm_l10;
    gm_tl572d7579hns gm_l11;
    gm_t62efos6ssciq gm_l12;
    {
        void * t7 = gm_l0;
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)t7));
        gm_f_canonicalize_epo7cln_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t8);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l5))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_l1 = t10;
    } else {
        void * t11 = gm_l0;
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)t11));
        gm_tnpifv20irnph t13;
        GM_ST(gm_b16_8, ((uint8_t *)&t13 + 0), t12);
        gm_b16_8 t14 = gm_f_format_bpl33sh_sso7d0d((void *)NULL, cx, NULL, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    {
        gm_b16_8 t16 = gm_l1;
        gm_f_read_manifest_u9uajvn_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t17) {
    } else {
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t18);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l6) + 8), 320);
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = (void *)(((uint8_t *)t19) + 352);
                gm_f_clear_pirklev(t20);
                void * t21 = gm_l0;
                void * t22 = (void *)(((uint8_t *)t21) + 392);
                gm_f_clear_s0loit2(t22);
                void * t23 = gm_l0;
                void * t24 = (void *)(((uint8_t *)t23) + 432);
                gm_f_clear_qd87n65(t24);
                void * t25 = gm_l0;
                void * t26 = (void *)(((uint8_t *)t25) + 512);
                gm_f_clear_2dh63dp(t26);
                void * t27 = gm_l0;
                void * t28 = (void *)(((uint8_t *)t27) + 552);
                gm_f_clear_qd87n65(t28);
                void * t29 = gm_l0;
                void * t30 = (void *)(((uint8_t *)t29) + 592);
                gm_f_clear_m4blb4l(t30);
                {
                    void * t31 = gm_l0;
                    gm_trqfvmjtt4sij t32;
                    gm_f_list_dc4p80b_sso7d0d((void *)&t32, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tin97tt4ud0s1 t33;
                    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t33 + 0), t32);
                    GM_ST(gm_tin97tt4ud0s1, (((uint8_t *)t31) + 640), t33);
                }
                void * t34 = gm_l0;
                void * t35 = (void *)(((uint8_t *)t34) + 680);
                gm_f_clear_rm1b3rc(t35);
                void * t36 = gm_l0;
                GM_ST(uint8_t, (((uint8_t *)t36) + 632), ((uint8_t)0));
                uint8_t t37 = (uint8_t)((((uint8_t *)&F.l2))[16] != 0);
                if (t37) {
                    gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                    gm_l3 = t38;
                } else {
                    gm_b16_8 t39 = gm_l1;
                    gm_f_file_name_em7v8lv_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l8))[16] != 0);
                    if (t40) {
                        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
                        gm_l7 = t41;
                    } else {
                        gm_b16_8 t42;
                        GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sr0hr1ep2j2vv));
                        GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(4));
                        gm_l7 = t42;
                    }
                    gm_b16_8 t43 = gm_l7;
                    gm_l3 = t43;
                }
                {
                    void * t44 = gm_l0;
                    gm_b16_8 t45 = gm_l1;
                    void * t46 = (void *)((uint8_t *)&F.l2);
                    gm_b16_8 t47 = gm_l3;
                    gm_tqa5rsrlv432m t48;
                    memset(&t48, 0, sizeof t48);
                    gm_f_walk_59naf6k_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t44, t45, t46, t47, &t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t49) {
                } else {
                    gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                    memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
                    ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t50);
                    goto gm_fdone;
                }
                void * t51 = gm_l0;
                uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t51) + 632));
                uint8_t t53 = (uint8_t)!t52;
                if (t53) {
                    goto gm_lb1;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t54 = gm_l0;
            uint64_t t55 = GM_LD(uint64_t, ((((uint8_t *)t54) + 352) + 8));
            uint8_t t56 = ((t55 == ((uint64_t)0ULL)));
            if (!t56) {
                goto gm_lb5;
            }
            void * t57 = gm_l0;
            uint64_t t58 = GM_LD(uint64_t, ((((uint8_t *)t57) + 392) + 8));
            uint8_t t59 = ((t58 == ((uint64_t)0ULL)));
            if (!t59) {
                goto gm_lb5;
            }
            {
                gm_tuu655st500b0 t60;
                memset(&t60, 0, sizeof t60);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 0;
                GM_ST(gm_tuu655st500b0, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t60);
                goto gm_fdone;
            }
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t61 = gm_l0;
        gm_f_verify_6e92ci2_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t61);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t62 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t62) {
    } else {
        gm_b16_8 t63 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t63);
        goto gm_fdone;
    }
    {
        void * t64 = gm_l0;
        gm_f_check_refresh_names_9ih3ok9_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t65 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t65) {
    } else {
        gm_b16_8 t66 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l11) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t66);
        goto gm_fdone;
    }
    {
        void * t67 = gm_l0;
        gm_f_build_lock_hmfdkj8_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t68) {
    } else {
        gm_b16_8 t69 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
        memset(&(*(gm_t8a9rhgj2oa25 *)gm_out), 0, sizeof (*(gm_t8a9rhgj2oa25 *)gm_out));
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t69);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l12) + 8), 40);
    }
    {
        void * t70 = gm_l0;
        gm_tin97tt4ud0s1 t71 = GM_LD(gm_tin97tt4ud0s1, (((uint8_t *)t70) + 640));
        gm_tin97tt4ud0s1 t72 = GM_LD(gm_tin97tt4ud0s1, ((uint8_t *)&F.l4));
        gm_t08dlk5fmn1l9 t73;
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t73 + 0), t71);
        GM_ST(gm_tin97tt4ud0s1, ((uint8_t *)&t73 + 40), t72);
        gm_tuu655st500b0 t74;
        GM_ST(uint8_t, (uint8_t *)&t74 + 81, 0);
        GM_ST(uint16_t, (uint8_t *)&t74 + 82, 0);
        GM_ST(uint32_t, (uint8_t *)&t74 + 84, 0);
        GM_ST(gm_t08dlk5fmn1l9, ((uint8_t *)&t74), t73);
        ((uint8_t *)&t74)[80] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out))[0] = 0;
        GM_ST(gm_tuu655st500b0, ((uint8_t *)&(*(gm_t8a9rhgj2oa25 *)gm_out) + 8), t74);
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
inline __attribute__((aligned(4))) void gm_f_subdir_of_gjqk3qb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_subdir_of_gjqk3qb F;
    gm_b16_8 gm_l0; /* co */
    gm_th2lqbo77pvsc gm_l1; /* sub */
    gm_b16_8 gm_l2; /* s */
    gm_b16_8 gm_l3; /* p */
    GM_STACK_CHECK(&F, 244u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    uint8_t t2 = (uint8_t)((((uint8_t *)a1))[16] != 0);
    if (t2) {
        gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_l2 = t3;
    } else {
        gm_b16_8 t4 = gm_l0;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t4);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6 = gm_l2;
        gm_b16_8 t7 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_canonicalize_epo7cln((void *)&gm_l4, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l3 = t9;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t10 = gm_l3;
    gm_b16_8 t11 = gm_l0;
    uint8_t t12 = gm_f_starts_with_ahdikpt((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t13 = (uint8_t)!t12;
    if (t13) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t14 = gm_l3;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t14);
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
inline __attribute__((aligned(4))) void gm_f_subdir_of_gjqk3qb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, const void * a1) {
    struct gm_fr_subdir_of_gjqk3qb F;
    gm_b16_8 gm_l0; /* co */
    gm_th2lqbo77pvsc gm_l1; /* sub */
    gm_b16_8 gm_l2; /* s */
    gm_b16_8 gm_l3; /* p */
    GM_STACK_CHECK(&F, 244u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l4;
    uint8_t t2 = (uint8_t)((((uint8_t *)a1))[16] != 0);
    if (t2) {
        gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)a1));
        gm_l2 = t3;
    } else {
        gm_b16_8 t4 = gm_l0;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t4);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
        goto gm_fdone;
    }
    {
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6 = gm_l2;
        gm_b16_8 t7 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_canonicalize_epo7cln_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t8) {
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l3 = t9;
    } else {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t10 = gm_l3;
    gm_b16_8 t11 = gm_l0;
    uint8_t t12 = gm_f_starts_with_ahdikpt_sso7d0d((void *)NULL, cx, NULL, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t13 = (uint8_t)!t12;
    if (t13) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t14 = gm_l3;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t14);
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
__attribute__((aligned(4))) void gm_f_verify_6e92ci2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_verify_6e92ci2 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_b16_8 gm_l4; /* root */
    gm_th2lqbo77pvsc gm_l5; /* expected */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l10; /* url */
    gm_th2lqbo77pvsc gm_l12; /* expected */
    GM_STACK_CHECK(&F, 1483u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l14;
    gm_tie69pa8pplgc gm_l15;
    gm_tl572d7579hns gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    gm_td6svc7gs468a gm_l18;
    gm_tie69pa8pplgc gm_l19;
    gm_tl572d7579hns gm_l20;
    void * t16 = gm_l0;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 352));
    gm_l1 = t17;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l2;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t23 = gm_l2;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l3), (((uint8_t *)t21) + (uintptr_t)t23 * 96), 96);
                        }
                        {
                            void * t24 = gm_l0;
                            void * t25 = (void *)(((uint8_t *)t24) + 432);
                            gm_t6ok5tvcjc200 t26 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l3));
                            gm_f_get_vc34oj2((void *)&gm_l14, t25, &t26);
                        }
                        uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                        if (!t27) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 492, 17);
                        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                        gm_l4 = t28;
                        {
                            memset(&gm_l5, 0, sizeof gm_l5);
                        }
                        {
                            {
                                {
                                    void * t29 = gm_l0;
                                    gm_t6ok5tvcjc200 t30 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l3));
                                    gm_f_locked_entry_4693mpc((void *)&gm_l15, t29, &t30);
                                }
                                uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l15))[168] != 0);
                                if (!t31) {
                                    goto gm_lb7;
                                }
                                {
                                    memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l15), 168);
                                }
                                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 96));
                                gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 40));
                                uint8_t t34 = (gm_eq0iqiubfm7e(((uint8_t *)&t32), ((uint8_t *)&t33)));
                                if (t34) {
                                    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 136));
                                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5), t35);
                                    ((uint8_t *)&gm_l5)[16] = 1;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            void * t36 = gm_l0;
                            gm_b16_8 t37 = gm_l4;
                            gm_b16_8 t38;
                            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s41sdeqq056ae));
                            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(8));
                            gm_t6ok5tvcjc200 t39 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l3));
                            gm_th2lqbo77pvsc t40 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l5));
                            gm_f_verify_one_7v4svsf((void *)&gm_l16, (void *)NULL, cx, NULL, t36, &t39, t37, &t40, t38);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                        if (t41) {
                        } else {
                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t42);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 491, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l2;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l0;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 392));
    gm_l7 = t46;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l8;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb8;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t52 = gm_l8;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t50) + (uintptr_t)t52 * 40), 40);
                        }
                        {
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_b16_8 t54;
                            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s2j8t1jqamft8));
                            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(4));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l17, t53, t54);
                        }
                        uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                        if (t55) {
                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                            gm_l10 = t56;
                        } else {
                            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_l10 = t57;
                        }
                        {
                            void * t58 = gm_l0;
                            gm_b16_8 t59 = gm_l10;
                            gm_f_archive_info_gq6dkee((void *)&gm_l18, t58, t59);
                        }
                        uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l18))[48] != 0);
                        if (!t60) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 501, 17);
                        {
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l18), 48);
                        }
                        {
                            memset(&gm_l12, 0, sizeof gm_l12);
                        }
                        {
                            {
                                {
                                    void * t61 = gm_l0;
                                    gm_t6ok5tvcjc200 t62 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l9));
                                    gm_f_locked_entry_4693mpc((void *)&gm_l19, t61, &t62);
                                }
                                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l19))[168] != 0);
                                if (!t63) {
                                    goto gm_lb14;
                                }
                                {
                                    memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l19), 168);
                                }
                                {
                                    gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 16));
                                    gm_tnpifv20irnph t65;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t64);
                                    gm_th2lqbo77pvsc t66 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l13) + 112));
                                    gm_b16_8 t67 = gm_f_format_9di2rrs((void *)NULL, cx, NULL, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                                    gm_th2lqbo77pvsc t69;
                                    GM_ST(uint8_t, (uint8_t *)&t69 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t69), t68);
                                    ((uint8_t *)&t69)[16] = 1;
                                    uint8_t t70 = (gm_eq0ogca82g1f(((uint8_t *)&t66), ((uint8_t *)&t69)));
                                    if (t70) {
                                        gm_b16_8 t71 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 136));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l12), t71);
                                        ((uint8_t *)&gm_l12)[16] = 1;
                                    }
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                        }
gm_lb13:;
                        {
                            void * t72 = gm_l0;
                            gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 32));
                            gm_b16_8 t74;
                            GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sllgtfi45c44a));
                            GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(7));
                            gm_t6ok5tvcjc200 t75 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l9));
                            gm_th2lqbo77pvsc t76 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l12));
                            gm_f_verify_one_7v4svsf((void *)&gm_l20, (void *)NULL, cx, NULL, t72, &t75, t73, &t76, t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (t77) {
                        } else {
                            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t78);
                            goto gm_fdone;
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 499, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t79 = gm_l8;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t80;
        }
    }
gm_lb8:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_verify_6e92ci2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_verify_6e92ci2 F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_b16_8 gm_l4; /* root */
    gm_th2lqbo77pvsc gm_l5; /* expected */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l10; /* url */
    gm_th2lqbo77pvsc gm_l12; /* expected */
    GM_STACK_CHECK(&F, 1483u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l14;
    gm_tie69pa8pplgc gm_l15;
    gm_tl572d7579hns gm_l16;
    gm_th2lqbo77pvsc gm_l17;
    gm_td6svc7gs468a gm_l18;
    gm_tie69pa8pplgc gm_l19;
    gm_tl572d7579hns gm_l20;
    void * t16 = gm_l0;
    gm_b16_8 t17 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 352));
    gm_l1 = t17;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t18 = gm_l2;
            uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t20 = (t18 < t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t23 = gm_l2;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l3), (((uint8_t *)t21) + (uintptr_t)t23 * 96), 96);
                        }
                        {
                            void * t24 = gm_l0;
                            void * t25 = (void *)(((uint8_t *)t24) + 432);
                            gm_t6ok5tvcjc200 t26 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l3));
                            gm_f_get_vc34oj2((void *)&gm_l14, t25, &t26);
                        }
                        uint8_t t27 = (uint8_t)((((uint8_t *)&gm_l14))[16] != 0);
                        if (!t27) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 492, 17);
                        gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l14));
                        gm_l4 = t28;
                        {
                            memset(&gm_l5, 0, sizeof gm_l5);
                        }
                        {
                            {
                                {
                                    void * t29 = gm_l0;
                                    gm_t6ok5tvcjc200 t30 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l3));
                                    gm_f_locked_entry_4693mpc((void *)&gm_l15, t29, &t30);
                                }
                                uint8_t t31 = (uint8_t)((((uint8_t *)&gm_l15))[168] != 0);
                                if (!t31) {
                                    goto gm_lb7;
                                }
                                {
                                    memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l15), 168);
                                }
                                gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 96));
                                gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 40));
                                uint8_t t34 = (gm_eq0iqiubfm7e(((uint8_t *)&t32), ((uint8_t *)&t33)));
                                if (t34) {
                                    gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 136));
                                    GM_ST(uint8_t, (uint8_t *)&gm_l5 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l5 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l5 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l5), t35);
                                    ((uint8_t *)&gm_l5)[16] = 1;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        {
                            void * t36 = gm_l0;
                            gm_b16_8 t37 = gm_l4;
                            gm_b16_8 t38;
                            GM_ST(void *, (uint8_t *)&t38, (void *)(gm_s41sdeqq056ae));
                            GM_ST(uintptr_t, (uint8_t *)&t38 + 8, (uintptr_t)(8));
                            gm_t6ok5tvcjc200 t39 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l3));
                            gm_th2lqbo77pvsc t40 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l5));
                            gm_f_verify_one_7v4svsf_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t36, &t39, t37, &t40, t38);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t41 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                        if (t41) {
                        } else {
                            gm_b16_8 t42 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l16) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t42);
                            goto gm_fdone;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 491, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l2;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t44;
        }
    }
gm_lb1:;
    void * t45 = gm_l0;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 392));
    gm_l7 = t46;
    gm_l8 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l8;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb8;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l7));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint64_t t52 = gm_l8;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l9), (((uint8_t *)t50) + (uintptr_t)t52 * 40), 40);
                        }
                        {
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_b16_8 t54;
                            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_s2j8t1jqamft8));
                            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(4));
                            gm_f_strip_prefix_b4949s8((void *)&gm_l17, t53, t54);
                        }
                        uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
                        if (t55) {
                            gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l17));
                            gm_l10 = t56;
                        } else {
                            gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                            gm_l10 = t57;
                        }
                        {
                            void * t58 = gm_l0;
                            gm_b16_8 t59 = gm_l10;
                            gm_f_archive_info_gq6dkee((void *)&gm_l18, t58, t59);
                        }
                        uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l18))[48] != 0);
                        if (!t60) gm_trap("unwrap of null", gm_srcpsceljs9unl1, 501, 17);
                        {
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)&gm_l18), 48);
                        }
                        {
                            memset(&gm_l12, 0, sizeof gm_l12);
                        }
                        {
                            {
                                {
                                    void * t61 = gm_l0;
                                    gm_t6ok5tvcjc200 t62 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l9));
                                    gm_f_locked_entry_4693mpc((void *)&gm_l19, t61, &t62);
                                }
                                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l19))[168] != 0);
                                if (!t63) {
                                    goto gm_lb14;
                                }
                                {
                                    memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l19), 168);
                                }
                                {
                                    gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 16));
                                    gm_tnpifv20irnph t65;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t64);
                                    gm_th2lqbo77pvsc t66 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l13) + 112));
                                    gm_b16_8 t67 = gm_f_format_9di2rrs_sso7d0d((void *)NULL, cx, NULL, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                                    gm_th2lqbo77pvsc t69;
                                    GM_ST(uint8_t, (uint8_t *)&t69 + 17, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t69), t68);
                                    ((uint8_t *)&t69)[16] = 1;
                                    uint8_t t70 = (gm_eq0ogca82g1f(((uint8_t *)&t66), ((uint8_t *)&t69)));
                                    if (t70) {
                                        gm_b16_8 t71 = GM_LD(gm_b16_8, (((uint8_t *)&F.l13) + 136));
                                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l12), t71);
                                        ((uint8_t *)&gm_l12)[16] = 1;
                                    }
                                }
                                goto gm_lb13;
                            }
gm_lb14:;
                        }
gm_lb13:;
                        {
                            void * t72 = gm_l0;
                            gm_b16_8 t73 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 32));
                            gm_b16_8 t74;
                            GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sllgtfi45c44a));
                            GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(7));
                            gm_t6ok5tvcjc200 t75 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l9));
                            gm_th2lqbo77pvsc t76 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l12));
                            gm_f_verify_one_7v4svsf_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t72, &t75, t73, &t76, t74);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t77 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (t77) {
                        } else {
                            gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l20) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t78);
                            goto gm_fdone;
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 499, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t79 = gm_l8;
            uint64_t t80 = (uint64_t)((uint64_t)t79 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t80;
        }
    }
gm_lb8:;
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_verify_one_7v4svsf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, const void * a3, gm_b16_8 a4) {
    struct gm_fr_verify_one_7v4svsf F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* root */
    gm_th2lqbo77pvsc gm_l3; /* expected */
    gm_b16_8 gm_l4; /* what */
    gm_b16_8 gm_l5; /* used */
    gm_b16_8 gm_l7; /* dirs */
    uint8_t gm_l8; /* fresh */
    gm_b16_8 gm_l9; /* e */
    gm_b16_8 gm_l10; /* sum */
    gm_b16_8 gm_l11; /* want */
    uint8_t gm_l12; /* whole */
    uint8_t gm_l13; /* legacy */
    gm_b16_8 gm_l14; /* name */
    GM_STACK_CHECK(&F, 1258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    uint8_t gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    gm_tqetrgo0q24b5 gm_l17;
    gm_t3ujhu6qph7de gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_b16_8 gm_l21;
    gm_t3ujhu6qph7de gm_l22;
    {
        void * t9 = gm_l0;
        void * t10 = (void *)(((uint8_t *)t9) + 472);
        gm_t6ok5tvcjc200 t11 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_vc34oj2((void *)&gm_l16, t10, &t11);
    }
    {
        {
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
            if (t12) {
                goto gm_lb2;
            }
            gm_l15 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l15 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 511, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l15;
    if (t13) {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t14 = gm_f_empty_slice_5nn7ph0();
    gm_l5 = t14;
    {
        {
            {
                void * t15 = gm_l0;
                void * t16 = (void *)(((uint8_t *)t15) + 512);
                gm_t6ok5tvcjc200 t17 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_8lrr240((void *)&gm_l17, t16, &t17);
            }
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l17))[40] != 0);
            if (!t18) {
                goto gm_lb5;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l17), 40);
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
            gm_l5 = t19;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    gm_b16_8 t20 = gm_l2;
    gm_b16_8 t21 = gm_l5;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
    gm_b16_8 t23 = gm_f_relative_scope_o0gj6og((void *)NULL, cx, NULL, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t23;
    gm_b16_8 t24 = gm_l2;
    void * t25 = gm_l0;
    gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)t25) + 312));
    uint8_t t27 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t26) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t26))) + i * 16, ((uint8_t *)&t24))) { t27 = 1; break; }
    uint8_t t28 = (uint8_t)(t27);
    gm_l8 = t28;
    {
        gm_b16_8 t29 = gm_l2;
        gm_b16_8 t30 = gm_l7;
        gm_f_scoped_checksum_c8n8p84((void *)&gm_l18, (void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t31) {
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        gm_l10 = t32;
    } else {
        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        gm_l9 = t33;
        uint8_t t34 = gm_l8;
        if (t34) {
            gm_b16_8 t35 = gm_l2;
            gm_ttln0d0hd70en t36 = gm_f_remove_tree_rp98g1s((void *)NULL, cx, NULL, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t37 = gm_l9;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        {
            uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t38) {
                goto gm_lb7;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l11 = t39;
            gm_b16_8 t40 = gm_l11;
            gm_b16_8 t41 = gm_l10;
            uint8_t t42 = (!gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
            if (t42) {
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t44 = ((t43 == ((uint64_t)1ULL)));
                if (t44) {
                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t46, gm_srcpsceljs9unl1, 522, 40);
                    uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                    uint8_t t48 = ((t47 == ((uint64_t)0ULL)));
                    gm_l19 = t48;
                } else {
                    gm_l19 = ((uint8_t)0);
                }
                uint8_t t49 = gm_l19;
                gm_l12 = t49;
                uint8_t t50 = gm_l12;
                uint8_t t51 = (uint8_t)!t50;
                if (t51) {
                    gm_b16_8 t52 = gm_l2;
                    gm_f_tree_checksum_k6o2imm((void *)&gm_l22, (void *)NULL, cx, NULL, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                    if (t53) {
                        gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                        gm_l21 = t54;
                    } else {
                        gm_b16_8 t55;
                        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(0));
                        gm_l21 = t55;
                    }
                    gm_b16_8 t56 = gm_l21;
                    gm_b16_8 t57 = gm_l11;
                    uint8_t t58 = (gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t57)));
                    gm_l20 = t58;
                } else {
                    gm_l20 = ((uint8_t)0);
                }
                uint8_t t59 = gm_l20;
                gm_l13 = t59;
                uint8_t t60 = gm_l13;
                uint8_t t61 = (uint8_t)!t60;
                if (t61) {
                    {
                        void * t62 = gm_l0;
                        gm_b16_8 t63 = gm_f_entry_name_qnlemsm((void *)NULL, cx, NULL, t62, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t63;
                    }
                    uint8_t t64 = gm_l8;
                    if (t64) {
                        gm_b16_8 t65 = gm_l2;
                        gm_ttln0d0hd70en t66 = gm_f_remove_tree_rp98g1s((void *)NULL, cx, NULL, t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_b16_8 t67 = gm_l14;
                            gm_b16_8 t68 = gm_l11;
                            gm_b16_8 t69 = gm_l10;
                            gm_tfeab279c16rr t70;
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t67);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 32), t69);
                            gm_b16_8 t71 = gm_f_format_vakr6l2((void *)NULL, cx, NULL, &t70);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t72);
                            goto gm_fdone;
                        }
                    }
                    {
                        gm_b16_8 t73 = gm_l14;
                        gm_b16_8 t74 = gm_l11;
                        gm_b16_8 t75 = gm_l10;
                        gm_b16_8 t76 = gm_l4;
                        gm_b16_8 t77 = gm_l2;
                        gm_tud7oovfvnf43 t78;
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t73);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 16), t74);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 32), t75);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 48), t76);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 64), t77);
                        gm_b16_8 t79 = gm_f_format_vuuumn8((void *)NULL, cx, NULL, &t78);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t80);
                        goto gm_fdone;
                    }
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    gm_b16_8 t81 = gm_l2;
    gm_b0_1 t82 = gm_f_mark_used_5dtkpil((void *)NULL, cx, NULL, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t83 = gm_l0;
        void * t84 = (void *)(((uint8_t *)t83) + 472);
        gm_b16_8 t85 = gm_l10;
        gm_b0_1 t86 = gm_f_put_1jc6f83((void *)NULL, cx, NULL, t84, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_verify_one_7v4svsf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, const void * a3, gm_b16_8 a4) {
    struct gm_fr_verify_one_7v4svsf F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l2; /* root */
    gm_th2lqbo77pvsc gm_l3; /* expected */
    gm_b16_8 gm_l4; /* what */
    gm_b16_8 gm_l5; /* used */
    gm_b16_8 gm_l7; /* dirs */
    uint8_t gm_l8; /* fresh */
    gm_b16_8 gm_l9; /* e */
    gm_b16_8 gm_l10; /* sum */
    gm_b16_8 gm_l11; /* want */
    uint8_t gm_l12; /* whole */
    uint8_t gm_l13; /* legacy */
    gm_b16_8 gm_l14; /* name */
    GM_STACK_CHECK(&F, 1258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    uint8_t gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    gm_tqetrgo0q24b5 gm_l17;
    gm_t3ujhu6qph7de gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_b16_8 gm_l21;
    gm_t3ujhu6qph7de gm_l22;
    {
        void * t9 = gm_l0;
        void * t10 = (void *)(((uint8_t *)t9) + 472);
        gm_t6ok5tvcjc200 t11 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
        gm_f_get_vc34oj2((void *)&gm_l16, t10, &t11);
    }
    {
        {
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
            if (t12) {
                goto gm_lb2;
            }
            gm_l15 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l15 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 511, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l15;
    if (t13) {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_b16_8 t14 = gm_f_empty_slice_5nn7ph0();
    gm_l5 = t14;
    {
        {
            {
                void * t15 = gm_l0;
                void * t16 = (void *)(((uint8_t *)t15) + 512);
                gm_t6ok5tvcjc200 t17 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)a1));
                gm_f_get_8lrr240((void *)&gm_l17, t16, &t17);
            }
            uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l17))[40] != 0);
            if (!t18) {
                goto gm_lb5;
            }
            {
                memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l17), 40);
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
            gm_l5 = t19;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    gm_b16_8 t20 = gm_l2;
    gm_b16_8 t21 = gm_l5;
    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&t21));
    gm_b16_8 t23 = gm_f_relative_scope_o0gj6og_sso7d0d((void *)NULL, cx, NULL, t20, t22);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t23;
    gm_b16_8 t24 = gm_l2;
    void * t25 = gm_l0;
    gm_b16_8 t26 = GM_LD(gm_b16_8, (((uint8_t *)t25) + 312));
    uint8_t t27 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t26) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t26))) + i * 16, ((uint8_t *)&t24))) { t27 = 1; break; }
    uint8_t t28 = (uint8_t)(t27);
    gm_l8 = t28;
    {
        gm_b16_8 t29 = gm_l2;
        gm_b16_8 t30 = gm_l7;
        gm_f_scoped_checksum_c8n8p84_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t31) {
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        gm_l10 = t32;
    } else {
        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
        gm_l9 = t33;
        uint8_t t34 = gm_l8;
        if (t34) {
            gm_b16_8 t35 = gm_l2;
            gm_ttln0d0hd70en t36 = gm_f_remove_tree_rp98g1s_sso7d0d((void *)NULL, cx, NULL, t35);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_b16_8 t37 = gm_l9;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t37);
        goto gm_fdone;
    }
    {
        {
            uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t38) {
                goto gm_lb7;
            }
            gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
            gm_l11 = t39;
            gm_b16_8 t40 = gm_l11;
            gm_b16_8 t41 = gm_l10;
            uint8_t t42 = (!gm_eq0iqiubfm7e(((uint8_t *)&t40), ((uint8_t *)&t41)));
            if (t42) {
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t44 = ((t43 == ((uint64_t)1ULL)));
                if (t44) {
                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t46, gm_srcpsceljs9unl1, 522, 40);
                    uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t45) + (uintptr_t)((uint64_t)0ULL) * 16) + 8));
                    uint8_t t48 = ((t47 == ((uint64_t)0ULL)));
                    gm_l19 = t48;
                } else {
                    gm_l19 = ((uint8_t)0);
                }
                uint8_t t49 = gm_l19;
                gm_l12 = t49;
                uint8_t t50 = gm_l12;
                uint8_t t51 = (uint8_t)!t50;
                if (t51) {
                    gm_b16_8 t52 = gm_l2;
                    gm_f_tree_checksum_k6o2imm_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t52);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                    if (t53) {
                        gm_b16_8 t54 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l22) + 8));
                        gm_l21 = t54;
                    } else {
                        gm_b16_8 t55;
                        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_sr4qbrk6tlgaa));
                        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(0));
                        gm_l21 = t55;
                    }
                    gm_b16_8 t56 = gm_l21;
                    gm_b16_8 t57 = gm_l11;
                    uint8_t t58 = (gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t57)));
                    gm_l20 = t58;
                } else {
                    gm_l20 = ((uint8_t)0);
                }
                uint8_t t59 = gm_l20;
                gm_l13 = t59;
                uint8_t t60 = gm_l13;
                uint8_t t61 = (uint8_t)!t60;
                if (t61) {
                    {
                        void * t62 = gm_l0;
                        gm_b16_8 t63 = gm_f_entry_name_qnlemsm_sso7d0d((void *)NULL, cx, NULL, t62, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l14 = t63;
                    }
                    uint8_t t64 = gm_l8;
                    if (t64) {
                        gm_b16_8 t65 = gm_l2;
                        gm_ttln0d0hd70en t66 = gm_f_remove_tree_rp98g1s_sso7d0d((void *)NULL, cx, NULL, t65);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            gm_b16_8 t67 = gm_l14;
                            gm_b16_8 t68 = gm_l11;
                            gm_b16_8 t69 = gm_l10;
                            gm_tfeab279c16rr t70;
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t67);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 16), t68);
                            GM_ST(gm_b16_8, ((uint8_t *)&t70 + 32), t69);
                            gm_b16_8 t71 = gm_f_format_vakr6l2_sso7d0d((void *)NULL, cx, NULL, &t70);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&t71));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t72);
                            goto gm_fdone;
                        }
                    }
                    {
                        gm_b16_8 t73 = gm_l14;
                        gm_b16_8 t74 = gm_l11;
                        gm_b16_8 t75 = gm_l10;
                        gm_b16_8 t76 = gm_l4;
                        gm_b16_8 t77 = gm_l2;
                        gm_tud7oovfvnf43 t78;
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t73);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 16), t74);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 32), t75);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 48), t76);
                        GM_ST(gm_b16_8, ((uint8_t *)&t78 + 64), t77);
                        gm_b16_8 t79 = gm_f_format_vuuumn8_sso7d0d((void *)NULL, cx, NULL, &t78);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t80);
                        goto gm_fdone;
                    }
                }
            }
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    gm_b16_8 t81 = gm_l2;
    gm_b0_1 t82 = gm_f_mark_used_5dtkpil_sso7d0d((void *)NULL, cx, NULL, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t83 = gm_l0;
        void * t84 = (void *)(((uint8_t *)t83) + 472);
        gm_b16_8 t85 = gm_l10;
        gm_b0_1 t86 = gm_f_put_1jc6f83_sso7d0d((void *)NULL, cx, NULL, t84, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)a1)), t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_walk_59naf6k(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_walk_59naf6k F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* dir */
    void * gm_l2; /* manifest */
    gm_b16_8 gm_l3; /* display */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint8_t gm_l9; /* any_fetched */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_b16_8 gm_l21; /* p */
    gm_b16_8 gm_l22; /* joined */
    gm_th2lqbo77pvsc gm_l23; /* canon */
    gm_b16_8 gm_l25; /* c */
    gm_b16_8 gm_l26; /* target */
    gm_b16_8 gm_l31; /* co */
    gm_b16_8 gm_l32; /* pkg_dir */
    gm_b16_8 gm_l34; /* n */
    gm_b16_8 gm_l38; /* co */
    gm_b16_8 gm_l39; /* pkg_dir */
    uint8_t gm_l41; /* dup */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    GM_STACK_CHECK(&F, 6045u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_toa5kh9gm9738 gm_l45;
    uint8_t gm_l46;
    uint8_t gm_l47;
    uint8_t gm_l48;
    gm_tqetrgo0q24b5 gm_l49;
    uint8_t gm_l50;
    uint8_t gm_l51;
    gm_tikairc198460 gm_l52;
    gm_tl572d7579hns gm_l53;
    gm_tmfqp43enl3pa gm_l54;
    gm_t3ujhu6qph7de gm_l55;
    gm_th2lqbo77pvsc gm_l56;
    gm_b16_8 gm_l57;
    gm_tikairc198460 gm_l58;
    gm_tl572d7579hns gm_l59;
    gm_tjdv8ltmrgtv0 gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    gm_b16_8 gm_l62;
    gm_tikairc198460 gm_l63;
    gm_b16_8 gm_l64;
    gm_tl572d7579hns gm_l65;
    {
        void * t51 = gm_l0;
        gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t51) + 680));
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
        gm_l5 = t53;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t54 = gm_l6;
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t56 = (t54 < t55);
                if (!t56) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t57 = gm_l6;
                        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t60 = gm_l6;
                        gm_tk9n3vlila9qg t61 = GM_LD(gm_tk9n3vlila9qg, (((uint8_t *)t58) + (uintptr_t)t60 * 40));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l45 + 0), t57);
                        GM_ST(gm_tk9n3vlila9qg, ((uint8_t *)&gm_l45 + 8), t61);
                    }
                    {
                        {
                            uint64_t t62 = GM_LD(uint64_t, ((uint8_t *)&gm_l45));
                            gm_l7 = t62;
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l45) + 8), 40);
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t64 = gm_l1;
                            uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
                            if (t65) {
                                gm_l9 = ((uint8_t)0);
                                void * t66 = gm_l0;
                                void * t67 = GM_LD(void *, (((uint8_t *)t66) + 680));
                                uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)t66) + 680) + 8));
                                uint64_t t69 = gm_l7;
                                uint64_t t70 = (uintptr_t)t69;
                                uint64_t t71 = (uintptr_t)t68;
                                if (t70 > t71 || t71 > (uintptr_t)t68) gm_trap_slice(t70, t71, t68, gm_srcpsceljs9unl1, 316, 22);
                                uint64_t t72 = ((uintptr_t)t68) - (uintptr_t)t69;
                                gm_b16_8 t73;
                                GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t67 + (uintptr_t)t69 * 40)));
                                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
                                gm_l10 = t73;
                                gm_l11 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t74 = gm_l11;
                                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint8_t t76 = (t74 < t75);
                                        if (!t76) {
                                            goto gm_lb6;
                                        }
                                        {
                                            void * t77 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t79 = gm_l11;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l12), (((uint8_t *)t77) + (uintptr_t)t79 * 40), 40);
                                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 32));
                                                    if (t80) {
                                                        gm_l9 = ((uint8_t)1);
                                                    }
                                                    goto gm_lb9;
                                                }
gm_lb10:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 316, 13);
                                            }
gm_lb9:;
                                        }
gm_lb8:;
                                        uint64_t t81 = gm_l11;
                                        uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
                                        gm_l11 = t82;
                                    }
                                }
gm_lb6:;
                                {
                                    {
                                        uint8_t t83 = (uint8_t)((((uint8_t *)&F.l4))[56] != 0);
                                        if (t83) {
                                            goto gm_lb12;
                                        }
                                        gm_l47 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l47 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 319, 16);
                                }
gm_lb11:;
                                uint8_t t84 = gm_l47;
                                if (t84) {
                                    gm_l46 = ((uint8_t)1);
                                } else {
                                    uint8_t t85 = gm_l9;
                                    gm_l46 = t85;
                                }
                                uint8_t t86 = gm_l46;
                                if (t86) {
                                    {
                                        gm_trqfvmjtt4sij t87;
                                        gm_f_list_epvducg((void *)&t87, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l13 = t87;
                                    }
                                    void * t88 = gm_l0;
                                    void * t89 = GM_LD(void *, (((uint8_t *)t88) + 680));
                                    uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 680) + 8));
                                    uint64_t t91 = gm_l7;
                                    uint64_t t92 = (uintptr_t)t91;
                                    uint64_t t93 = (uintptr_t)t90;
                                    if (t92 > t93 || t93 > (uintptr_t)t90) gm_trap_slice(t92, t93, t90, gm_srcpsceljs9unl1, 321, 26);
                                    uint64_t t94 = ((uintptr_t)t90) - (uintptr_t)t91;
                                    gm_b16_8 t95;
                                    GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t89 + (uintptr_t)t91 * 40)));
                                    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
                                    gm_l14 = t95;
                                    gm_l15 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t96 = gm_l15;
                                            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t98 = (t96 < t97);
                                            if (!t98) {
                                                goto gm_lb14;
                                            }
                                            {
                                                void * t99 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t101 = gm_l15;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l16), (((uint8_t *)t99) + (uintptr_t)t101 * 40), 40);
                                                        void * t102 = (void *)((uint8_t *)&F.l13);
                                                        gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&F.l16) + 16));
                                                        gm_b0_1 t104 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t102, t103);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 321, 17);
                                                }
gm_lb17:;
                                            }
gm_lb16:;
                                            uint64_t t105 = gm_l15;
                                            uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t106;
                                        }
                                    }
gm_lb14:;
                                    void * t107 = (void *)((uint8_t *)&F.l13);
                                    gm_b16_8 t108 = gm_l3;
                                    gm_b0_1 t109 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t107, t108);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                        gm_b16_8 t112;
                                        GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sdbvaa960ee0f));
                                        GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(4));
                                        gm_b16_8 t113 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t111, t112);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tnpifv20irnph t114;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t113);
                                        gm_b16_8 t115 = gm_f_format_fnh5q7b((void *)NULL, cx, NULL, t114);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t116);
                                        goto gm_fdone;
                                    }
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 313, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t117 = gm_l6;
                uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t118;
            }
        }
gm_lb1:;
    }
    {
        void * t119 = gm_l0;
        void * t120 = (void *)(((uint8_t *)t119) + 640);
        gm_b16_8 t121 = gm_l1;
        gm_f_deps_of_i4no6j9((void *)&gm_l49, t120, t121);
        {
            {
                uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l49))[40] != 0);
                if (t122) {
                    goto gm_lb20;
                }
                gm_l48 = ((uint8_t)0);
                goto gm_lb19;
            }
gm_lb20:;
            {
                gm_l48 = ((uint8_t)1);
                goto gm_lb19;
            }
gm_lb21:;
            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 328, 8);
        }
gm_lb19:;
        uint8_t t123 = gm_l48;
        if (t123) {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t124 = gm_l0;
        void * t125 = (void *)(((uint8_t *)t124) + 680);
        gm_b16_8 t126 = gm_l1;
        gm_b16_8 t127 = gm_l3;
        {
            {
                uint8_t t128 = (uint8_t)((((uint8_t *)&F.l4))[56] != 0);
                if (t128) {
                    goto gm_lb23;
                }
                gm_l50 = ((uint8_t)0);
                goto gm_lb22;
            }
gm_lb23:;
            {
                gm_l50 = ((uint8_t)1);
                goto gm_lb22;
            }
gm_lb24:;
            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 329, 62);
        }
gm_lb22:;
        uint8_t t129 = gm_l50;
        gm_tk9n3vlila9qg t130;
        GM_ST(uint8_t, (uint8_t *)&t130 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t130 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t130 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t126);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 16), t127);
        GM_ST(uint8_t, ((uint8_t *)&t130 + 32), t129);
        gm_b0_1 t131 = gm_f_push_fp6nnvl((void *)NULL, cx, NULL, t125, &t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t132;
        gm_f_list_0pjrgaq((void *)&t132, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t132;
        void * t133 = gm_l2;
        gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)t133) + 48));
        gm_l18 = t134;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t135 = gm_l19;
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t137 = (t135 < t136);
                    if (!t137) {
                        goto gm_lb25;
                    }
                    {
                        {
                            void * t138 = GM_LD(void *, ((uint8_t *)&gm_l18));
                            uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint64_t t140 = gm_l19;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l20), (((uint8_t *)t138) + (uintptr_t)t140 * 128), 128);
                                            {
                                                {
                                                    {
                                                        uint8_t t141 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 24) + 0));
                                                        uint8_t t142 = (uint8_t)(t141 == ((uint8_t)0ULL));
                                                        if (!t142) {
                                                            goto gm_lb31;
                                                        }
                                                        gm_b16_8 t143 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l20) + 24) + 8));
                                                        gm_l21 = t143;
                                                        gm_b16_8 t144 = gm_l1;
                                                        gm_b16_8 t145 = gm_l21;
                                                        gm_b16_8 t146 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t144, t145);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t147 = gm_f_normalize_bch4n2l((void *)NULL, cx, NULL, t146);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l22 = t147;
                                                        {
                                                            gm_b16_8 t148 = gm_l22;
                                                            gm_f_canonicalize_epo7cln((void *)&gm_l23, (void *)NULL, cx, NULL, t148);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            {
                                                                uint8_t t149 = (uint8_t)((((uint8_t *)&F.l4))[56] != 0);
                                                                if (!t149) {
                                                                    goto gm_lb33;
                                                                }
                                                                memmove(((uint8_t *)&F.l24), ((uint8_t *)&F.l4), 56);
                                                                {
                                                                    {
                                                                        uint8_t t150 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                                                                        if (!t150) {
                                                                            goto gm_lb35;
                                                                        }
                                                                        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                                                                        gm_l25 = t151;
                                                                        gm_b16_8 t152 = gm_l25;
                                                                        gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)&F.l24) + 40));
                                                                        uint8_t t154 = gm_f_starts_with_ahdikpt((void *)NULL, cx, NULL, t152, t153);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        uint8_t t155 = (uint8_t)!t154;
                                                                        if (t155) {
                                                                            gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                            gm_b16_8 t157 = gm_l3;
                                                                            gm_b16_8 t158 = gm_l21;
                                                                            gm_tfeab279c16rr t159;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t156);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 16), t157);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 32), t158);
                                                                            gm_b16_8 t160 = gm_f_format_0c1hioc((void *)NULL, cx, NULL, &t159);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t161);
                                                                            goto gm_fdone;
                                                                        }
                                                                        void * t162 = gm_l0;
                                                                        gm_b16_8 t163 = gm_l25;
                                                                        gm_b0_1 t164 = gm_f_add_scope_tlljgta((void *)NULL, cx, NULL, t162, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l24)), t163);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        goto gm_lb34;
                                                                    }
gm_lb35:;
                                                                    {
                                                                        gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                        gm_b16_8 t166 = gm_l3;
                                                                        gm_b16_8 t167 = gm_l21;
                                                                        gm_tfeab279c16rr t168;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 0), t165);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 16), t166);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 32), t167);
                                                                        gm_b16_8 t169 = gm_f_format_o83d7mn((void *)NULL, cx, NULL, &t168);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t170);
                                                                        goto gm_fdone;
                                                                    }
                                                                }
gm_lb34:;
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                        }
gm_lb32:;
                                                        uint8_t t171 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                                                        if (t171) {
                                                            gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                                                            gm_l26 = t172;
                                                        } else {
                                                            gm_b16_8 t173 = gm_l22;
                                                            gm_l26 = t173;
                                                        }
                                                        {
                                                            void * t174 = (void *)((uint8_t *)&F.l17);
                                                            gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t176 = gm_l26;
                                                            uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 120));
                                                            gm_tk9n3vlila9qg t178;
                                                            GM_ST(uint8_t, (uint8_t *)&t178 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t178 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t178 + 36, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t178 + 0), t175);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t178 + 16), t176);
                                                            GM_ST(uint8_t, ((uint8_t *)&t178 + 32), t177);
                                                            gm_b0_1 t179 = gm_f_push_i535kr1((void *)NULL, cx, NULL, t174, &t178);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    {
                                                                        uint8_t t180 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                                                                        if (t180) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_l51 = ((uint8_t)0);
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                    {
                                                                        gm_l51 = ((uint8_t)1);
                                                                        goto gm_lb38;
                                                                    }
gm_lb40:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 348, 20);
                                                                }
gm_lb38:;
                                                                uint8_t t181 = gm_l51;
                                                                if (!t181) {
                                                                    goto gm_lb37;
                                                                }
                                                                gm_b16_8 t182 = gm_l26;
                                                                gm_b16_8 t183;
                                                                GM_ST(void *, (uint8_t *)&t183, (void *)(gm_se24c7hpp401n));
                                                                GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(10));
                                                                gm_b16_8 t184 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t182, t183);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t185 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t184);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                if (!t185) {
                                                                    goto gm_lb37;
                                                                }
                                                                {
                                                                    gm_b16_8 t186 = gm_l26;
                                                                    gm_f_read_manifest_u9uajvn((void *)&gm_l52, (void *)NULL, cx, NULL, t186);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                uint8_t t187 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                                                                if (t187) {
                                                                } else {
                                                                    gm_b16_8 t188 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t188);
                                                                    goto gm_fdone;
                                                                }
                                                                {
                                                                    memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l52) + 8), 320);
                                                                }
                                                                {
                                                                    void * t189 = gm_l0;
                                                                    gm_b16_8 t190 = gm_l26;
                                                                    void * t191 = (void *)((uint8_t *)&F.l27);
                                                                    gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                    gm_tqa5rsrlv432m t193 = GM_LD(gm_tqa5rsrlv432m, ((uint8_t *)&F.l4));
                                                                    gm_f_walk_59naf6k((void *)&gm_l53, (void *)NULL, cx, NULL, t189, t190, t191, t192, &t193);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                uint8_t t194 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                                                                if (t194) {
                                                                } else {
                                                                    gm_b16_8 t195 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t195);
                                                                    goto gm_fdone;
                                                                }
                                                                goto gm_lb36;
                                                            }
gm_lb37:;
                                                        }
gm_lb36:;
                                                        goto gm_lb30;
                                                    }
gm_lb31:;
                                                }
                                                {
                                                    {
                                                        uint8_t t196 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 24) + 0));
                                                        uint8_t t197 = (uint8_t)(t196 == ((uint8_t)1ULL));
                                                        if (!t197) {
                                                            goto gm_lb41;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l28), ((((uint8_t *)&F.l20) + 24) + 8), 88);
                                                        }
                                                        {
                                                            gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            gm_b16_8 t199 = gm_f_normalize_url_faghdja(t198);
                                                            gm_th2lqbo77pvsc t200 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l28) + 64));
                                                            GM_ST(gm_b16_8, ((uint8_t *)&F.l29 + 0), t199);
                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l29 + 16), t200);
                                                        }
                                                        {
                                                            void * t201 = gm_l0;
                                                            gm_b16_8 t202 = gm_l3;
                                                            gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            gm_toq2f2q4opoa3 t205 = GM_LD(gm_toq2f2q4opoa3, (((uint8_t *)&F.l28) + 16));
                                                            gm_t2f6hp2vik01f t206;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t202);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t206 + 16), t203);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t206 + 32), t204);
                                                            GM_ST(gm_toq2f2q4opoa3, ((uint8_t *)&t206 + 48), t205);
                                                            gm_b0_1 t207 = gm_f_add_req_klu87ju((void *)NULL, cx, NULL, t201, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)), &t206);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t208 = gm_l0;
                                                            gm_t6ok5tvcjc200 t209 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l29));
                                                            gm_f_choose_9ee155u((void *)&gm_l54, (void *)NULL, cx, NULL, t208, &t209);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t210 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                                                        if (t210) {
                                                        } else {
                                                            gm_b16_8 t211 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t211);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l30), (((uint8_t *)&gm_l54) + 8), 56);
                                                        }
                                                        {
                                                            void * t212 = gm_l0;
                                                            gm_t6ok5tvcjc200 t213 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l29));
                                                            gm_t8qqrlhb610a2 t214 = GM_LD(gm_t8qqrlhb610a2, ((uint8_t *)&F.l30));
                                                            gm_f_ensure_checkout_hvmsso1((void *)&gm_l55, (void *)NULL, cx, NULL, t212, &t213, &t214);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t215 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                                        if (t215) {
                                                        } else {
                                                            gm_b16_8 t216 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t216);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t217 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                                        gm_l31 = t217;
                                                        {
                                                            gm_b16_8 t218 = gm_l31;
                                                            gm_th2lqbo77pvsc t219 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l28) + 64));
                                                            gm_f_subdir_of_gjqk3qb((void *)&gm_l56, (void *)NULL, cx, NULL, t218, &t219);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t220 = (uint8_t)((((uint8_t *)&gm_l56))[16] != 0);
                                                        if (t220) {
                                                            gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l56));
                                                            gm_l32 = t221;
                                                        } else {
                                                            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            uint8_t t224 = (uint8_t)(((((uint8_t *)&F.l28) + 64))[16] != 0);
                                                            if (t224) {
                                                                gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 64));
                                                                gm_l57 = t225;
                                                            } else {
                                                                gm_b16_8 t226;
                                                                GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sr4qbrk6tlgaa));
                                                                GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(0));
                                                                gm_l57 = t226;
                                                            }
                                                            gm_b16_8 t227 = gm_l57;
                                                            gm_tfeab279c16rr t228;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t222);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t223);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 32), t227);
                                                            gm_b16_8 t229 = gm_f_format_lbar0n6((void *)NULL, cx, NULL, &t228);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t230);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t231 = gm_l32;
                                                        gm_b16_8 t232;
                                                        GM_ST(void *, (uint8_t *)&t232, (void *)(gm_se24c7hpp401n));
                                                        GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(10));
                                                        gm_b16_8 t233 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t231, t232);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t234 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t233);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t235 = (uint8_t)!t234;
                                                        if (t235) {
                                                            gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            gm_t6j6smj7qoctu t238;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t238 + 0), t236);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t238 + 16), t237);
                                                            gm_b16_8 t239 = gm_f_format_ro2n9te((void *)NULL, cx, NULL, &t238);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&t239));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t240);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            void * t241 = gm_l0;
                                                            gm_b0_1 t242 = gm_f_record_dep_84vd3la((void *)NULL, cx, NULL, t241, &(*(gm_tqa5rsrlv432m *)((uint8_t *)&F.l4)), &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t243 = gm_l0;
                                                            gm_b16_8 t244 = gm_l32;
                                                            gm_b0_1 t245 = gm_f_add_scope_tlljgta((void *)NULL, cx, NULL, t243, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)), t244);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t246 = (void *)((uint8_t *)&F.l17);
                                                            gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t248 = gm_l32;
                                                            uint8_t t249 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 120));
                                                            gm_tk9n3vlila9qg t250;
                                                            GM_ST(uint8_t, (uint8_t *)&t250 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t250 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t250 + 36, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t250 + 0), t247);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t250 + 16), t248);
                                                            GM_ST(uint8_t, ((uint8_t *)&t250 + 32), t249);
                                                            gm_b0_1 t251 = gm_f_push_i535kr1((void *)NULL, cx, NULL, t246, &t250);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            gm_b16_8 t252 = gm_l32;
                                                            gm_f_read_manifest_u9uajvn((void *)&gm_l58, (void *)NULL, cx, NULL, t252);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                                                        if (t253) {
                                                        } else {
                                                            gm_b16_8 t254 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l58) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t254);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l33), (((uint8_t *)&gm_l58) + 8), 320);
                                                        }
                                                        {
                                                            {
                                                                uint8_t t255 = (uint8_t)((((uint8_t *)&F.l33))[16] != 0);
                                                                if (!t255) {
                                                                    goto gm_lb43;
                                                                }
                                                                gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
                                                                gm_l34 = t256;
                                                                void * t257 = gm_l0;
                                                                void * t258 = (void *)(((uint8_t *)t257) + 552);
                                                                gm_b16_8 t259 = gm_l34;
                                                                gm_b0_1 t260 = gm_f_put_1jc6f83((void *)NULL, cx, NULL, t258, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)), t259);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb42;
                                                            }
gm_lb43:;
                                                        }
gm_lb42:;
                                                        {
                                                            void * t261 = gm_l0;
                                                            gm_b16_8 t262 = gm_l32;
                                                            void * t263 = (void *)((uint8_t *)&F.l33);
                                                            gm_b16_8 t264 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t265 = gm_l31;
                                                            gm_t6ok5tvcjc200 t266 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l29));
                                                            gm_tbqru6ibafrpr t267;
                                                            GM_ST(gm_t6ok5tvcjc200, ((uint8_t *)&t267 + 0), t266);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t267 + 40), t265);
                                                            gm_tqa5rsrlv432m t268;
                                                            GM_ST(uint8_t, (uint8_t *)&t268 + 57, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t268 + 58, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t268 + 60, 0);
                                                            GM_ST(gm_tbqru6ibafrpr, ((uint8_t *)&t268), t267);
                                                            ((uint8_t *)&t268)[56] = 1;
                                                            gm_f_walk_59naf6k((void *)&gm_l59, (void *)NULL, cx, NULL, t261, t262, t263, t264, &t268);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t269 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                                                        if (t269) {
                                                        } else {
                                                            gm_b16_8 t270 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l59) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t270);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb30;
                                                    }
gm_lb41:;
                                                }
                                                {
                                                    {
                                                        uint8_t t271 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 24) + 0));
                                                        uint8_t t272 = (uint8_t)(t271 == ((uint8_t)2ULL));
                                                        if (!t272) {
                                                            goto gm_lb44;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l35), ((((uint8_t *)&F.l20) + 24) + 8), 64);
                                                        }
                                                        {
                                                            void * t273 = gm_l0;
                                                            gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_tt008mgut8glb t275 = GM_LD(gm_tt008mgut8glb, ((uint8_t *)&F.l35));
                                                            gm_f_ensure_archive_70kh53q((void *)&gm_l60, (void *)NULL, cx, NULL, t273, t274, &t275);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t276 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                                                        if (t276) {
                                                        } else {
                                                            gm_b16_8 t277 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t277);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l36), (((uint8_t *)&gm_l60) + 8), 48);
                                                        }
                                                        {
                                                            gm_b16_8 t278 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                            gm_tnpifv20irnph t279;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t278);
                                                            gm_b16_8 t280 = gm_f_format_s20j3pl((void *)NULL, cx, NULL, t279);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                                                            gm_th2lqbo77pvsc t282 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l35) + 40));
                                                            GM_ST(gm_b16_8, ((uint8_t *)&F.l37 + 0), t281);
                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l37 + 16), t282);
                                                        }
                                                        gm_b16_8 t283 = GM_LD(gm_b16_8, (((uint8_t *)&F.l36) + 32));
                                                        gm_l38 = t283;
                                                        {
                                                            gm_b16_8 t284 = gm_l38;
                                                            gm_th2lqbo77pvsc t285 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l35) + 40));
                                                            gm_f_subdir_of_gjqk3qb((void *)&gm_l61, (void *)NULL, cx, NULL, t284, &t285);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t286 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                                                        if (t286) {
                                                            gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                                                            gm_l39 = t287;
                                                        } else {
                                                            gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t289 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                            uint8_t t290 = (uint8_t)(((((uint8_t *)&F.l35) + 40))[16] != 0);
                                                            if (t290) {
                                                                gm_b16_8 t291 = GM_LD(gm_b16_8, (((uint8_t *)&F.l35) + 40));
                                                                gm_l62 = t291;
                                                            } else {
                                                                gm_b16_8 t292;
                                                                GM_ST(void *, (uint8_t *)&t292, (void *)(gm_sr4qbrk6tlgaa));
                                                                GM_ST(uintptr_t, (uint8_t *)&t292 + 8, (uintptr_t)(0));
                                                                gm_l62 = t292;
                                                            }
                                                            gm_b16_8 t293 = gm_l62;
                                                            gm_tfeab279c16rr t294;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t294 + 0), t288);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t294 + 16), t289);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t294 + 32), t293);
                                                            gm_b16_8 t295 = gm_f_format_lbar0n6((void *)NULL, cx, NULL, &t294);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t296 = GM_LD(gm_b16_8, ((uint8_t *)&t295));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t296);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t297 = gm_l39;
                                                        gm_b16_8 t298;
                                                        GM_ST(void *, (uint8_t *)&t298, (void *)(gm_se24c7hpp401n));
                                                        GM_ST(uintptr_t, (uint8_t *)&t298 + 8, (uintptr_t)(10));
                                                        gm_b16_8 t299 = gm_f_join_sb1m5es((void *)NULL, cx, NULL, t297, t298);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t300 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t299);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t301 = (uint8_t)!t300;
                                                        if (t301) {
                                                            gm_b16_8 t302 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                            gm_t6j6smj7qoctu t304;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t304 + 0), t302);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t304 + 16), t303);
                                                            gm_b16_8 t305 = gm_f_format_ro2n9te((void *)NULL, cx, NULL, &t304);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t306);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            void * t307 = gm_l0;
                                                            gm_b0_1 t308 = gm_f_record_dep_84vd3la((void *)NULL, cx, NULL, t307, &(*(gm_tqa5rsrlv432m *)((uint8_t *)&F.l4)), &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t309 = gm_l0;
                                                            gm_b16_8 t310 = gm_l39;
                                                            gm_b0_1 t311 = gm_f_add_scope_tlljgta((void *)NULL, cx, NULL, t309, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)), t310);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t312 = (void *)((uint8_t *)&F.l17);
                                                            gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t314 = gm_l39;
                                                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 120));
                                                            gm_tk9n3vlila9qg t316;
                                                            GM_ST(uint8_t, (uint8_t *)&t316 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t316 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t316 + 36, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t316 + 0), t313);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t316 + 16), t314);
                                                            GM_ST(uint8_t, ((uint8_t *)&t316 + 32), t315);
                                                            gm_b0_1 t317 = gm_f_push_i535kr1((void *)NULL, cx, NULL, t312, &t316);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            gm_b16_8 t318 = gm_l39;
                                                            gm_f_read_manifest_u9uajvn((void *)&gm_l63, (void *)NULL, cx, NULL, t318);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t319 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                                        if (t319) {
                                                        } else {
                                                            gm_b16_8 t320 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l63) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t320);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l63) + 8), 320);
                                                        }
                                                        {
                                                            void * t321 = gm_l0;
                                                            void * t322 = (void *)(((uint8_t *)t321) + 552);
                                                            uint8_t t323 = (uint8_t)((((uint8_t *)&F.l40))[16] != 0);
                                                            gm_t6ok5tvcjc200 t324 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l37));
                                                            if (t323) {
                                                                gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&F.l40));
                                                                gm_l64 = t325;
                                                            } else {
                                                                gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                gm_l64 = t326;
                                                            }
                                                            gm_b16_8 t327 = gm_l64;
                                                            gm_b0_1 t328 = gm_f_put_1jc6f83((void *)NULL, cx, NULL, t322, &t324, t327);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t329 = gm_l0;
                                                        void * t330 = (void *)(((uint8_t *)t329) + 272);
                                                        gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                        gm_b0_1 t332 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t330, t331);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l41 = ((uint8_t)0);
                                                        void * t333 = gm_l0;
                                                        gm_b16_8 t334 = GM_LD(gm_b16_8, (((uint8_t *)t333) + 392));
                                                        gm_l42 = t334;
                                                        gm_l43 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t335 = gm_l43;
                                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                uint8_t t337 = (t335 < t336);
                                                                if (!t337) {
                                                                    goto gm_lb45;
                                                                }
                                                                {
                                                                    void * t338 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                    uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                    uint64_t t340 = gm_l43;
                                                                    {
                                                                        {
                                                                            {
                                                                                memmove(((uint8_t *)&F.l44), (((uint8_t *)t338) + (uintptr_t)t340 * 40), 40);
                                                                            }
                                                                            {
                                                                                uint8_t t341 = gm_f_key_equal_n71njnf(&(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l44)), &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)));
                                                                                if (t341) {
                                                                                    gm_l41 = ((uint8_t)1);
                                                                                }
                                                                            }
                                                                            goto gm_lb48;
                                                                        }
gm_lb49:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 388, 17);
                                                                    }
gm_lb48:;
                                                                }
gm_lb47:;
                                                                uint64_t t342 = gm_l43;
                                                                uint64_t t343 = (uint64_t)((uint64_t)t342 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l43 = t343;
                                                            }
                                                        }
gm_lb45:;
                                                        uint8_t t344 = gm_l41;
                                                        uint8_t t345 = (uint8_t)!t344;
                                                        if (t345) {
                                                            void * t346 = gm_l0;
                                                            void * t347 = (void *)(((uint8_t *)t346) + 392);
                                                            gm_b0_1 t348 = gm_f_push_d61dqrj_2((void *)NULL, cx, NULL, t347, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t349 = gm_l0;
                                                            gm_b16_8 t350 = gm_l39;
                                                            void * t351 = (void *)((uint8_t *)&F.l40);
                                                            gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t353 = gm_l38;
                                                            gm_t6ok5tvcjc200 t354 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l37));
                                                            gm_tbqru6ibafrpr t355;
                                                            GM_ST(gm_t6ok5tvcjc200, ((uint8_t *)&t355 + 0), t354);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t355 + 40), t353);
                                                            gm_tqa5rsrlv432m t356;
                                                            GM_ST(uint8_t, (uint8_t *)&t356 + 57, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t356 + 58, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t356 + 60, 0);
                                                            GM_ST(gm_tbqru6ibafrpr, ((uint8_t *)&t356), t355);
                                                            ((uint8_t *)&t356)[56] = 1;
                                                            gm_f_walk_59naf6k((void *)&gm_l65, (void *)NULL, cx, NULL, t349, t350, t351, t352, &t356);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t357 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                                        if (t357) {
                                                        } else {
                                                            gm_b16_8 t358 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l65) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t358);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb30;
                                                    }
gm_lb44:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 332, 9);
                                                }
                                            }
gm_lb30:;
                                        }
                                        {
                                            goto gm_lb28;
                                        }
                                    }
gm_lb29:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 331, 5);
                                }
                            }
gm_lb28:;
                        }
                    }
gm_lb27:;
                }
                {
                    uint64_t t359 = gm_l19;
                    uint64_t t360 = (uint64_t)((uint64_t)t359 + (uint64_t)((uint64_t)1ULL));
                    gm_l19 = t360;
                }
            }
        }
gm_lb25:;
    }
    {
        void * t361 = gm_l0;
        void * t362 = (void *)(((uint8_t *)t361) + 680);
        gm_ta2tdjm589013 t363;
        gm_f_pop_rnfkbb9((void *)&t363, t362);
        void * t364 = gm_l0;
        void * t365 = (void *)(((uint8_t *)t364) + 640);
        gm_b16_8 t366 = gm_l1;
        gm_trqfvmjtt4sij t367 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l17));
        gm_tl7hpf5nlilqq t368;
        GM_ST(gm_b16_8, ((uint8_t *)&t368 + 0), t366);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t368 + 16), t367);
        gm_b0_1 t369 = gm_f_push_7mbittu((void *)NULL, cx, NULL, t365, &t368);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_walk_59naf6k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, void * a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_walk_59naf6k F;
    void * gm_l0; /* r */
    gm_b16_8 gm_l1; /* dir */
    void * gm_l2; /* manifest */
    gm_b16_8 gm_l3; /* display */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* i */
    uint8_t gm_l9; /* any_fetched */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    gm_b16_8 gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    gm_b16_8 gm_l21; /* p */
    gm_b16_8 gm_l22; /* joined */
    gm_th2lqbo77pvsc gm_l23; /* canon */
    gm_b16_8 gm_l25; /* c */
    gm_b16_8 gm_l26; /* target */
    gm_b16_8 gm_l31; /* co */
    gm_b16_8 gm_l32; /* pkg_dir */
    gm_b16_8 gm_l34; /* n */
    gm_b16_8 gm_l38; /* co */
    gm_b16_8 gm_l39; /* pkg_dir */
    uint8_t gm_l41; /* dup */
    gm_b16_8 gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    GM_STACK_CHECK(&F, 6045u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_toa5kh9gm9738 gm_l45;
    uint8_t gm_l46;
    uint8_t gm_l47;
    uint8_t gm_l48;
    gm_tqetrgo0q24b5 gm_l49;
    uint8_t gm_l50;
    uint8_t gm_l51;
    gm_tikairc198460 gm_l52;
    gm_tl572d7579hns gm_l53;
    gm_tmfqp43enl3pa gm_l54;
    gm_t3ujhu6qph7de gm_l55;
    gm_th2lqbo77pvsc gm_l56;
    gm_b16_8 gm_l57;
    gm_tikairc198460 gm_l58;
    gm_tl572d7579hns gm_l59;
    gm_tjdv8ltmrgtv0 gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    gm_b16_8 gm_l62;
    gm_tikairc198460 gm_l63;
    gm_b16_8 gm_l64;
    gm_tl572d7579hns gm_l65;
    {
        void * t51 = gm_l0;
        gm_b16_8 t52 = GM_LD(gm_b16_8, (((uint8_t *)t51) + 680));
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
        gm_l5 = t53;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t54 = gm_l6;
                uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t56 = (t54 < t55);
                if (!t56) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t57 = gm_l6;
                        void * t58 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint64_t t60 = gm_l6;
                        gm_tk9n3vlila9qg t61 = GM_LD(gm_tk9n3vlila9qg, (((uint8_t *)t58) + (uintptr_t)t60 * 40));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l45 + 0), t57);
                        GM_ST(gm_tk9n3vlila9qg, ((uint8_t *)&gm_l45 + 8), t61);
                    }
                    {
                        {
                            uint64_t t62 = GM_LD(uint64_t, ((uint8_t *)&gm_l45));
                            gm_l7 = t62;
                            memmove(((uint8_t *)&F.l8), (((uint8_t *)&gm_l45) + 8), 40);
                            gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
                            gm_b16_8 t64 = gm_l1;
                            uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
                            if (t65) {
                                gm_l9 = ((uint8_t)0);
                                void * t66 = gm_l0;
                                void * t67 = GM_LD(void *, (((uint8_t *)t66) + 680));
                                uint64_t t68 = GM_LD(uint64_t, ((((uint8_t *)t66) + 680) + 8));
                                uint64_t t69 = gm_l7;
                                uint64_t t70 = (uintptr_t)t69;
                                uint64_t t71 = (uintptr_t)t68;
                                if (t70 > t71 || t71 > (uintptr_t)t68) gm_trap_slice(t70, t71, t68, gm_srcpsceljs9unl1, 316, 22);
                                uint64_t t72 = ((uintptr_t)t68) - (uintptr_t)t69;
                                gm_b16_8 t73;
                                GM_ST(void *, (uint8_t *)&t73, (void *)(((uint8_t *)t67 + (uintptr_t)t69 * 40)));
                                GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(t72));
                                gm_l10 = t73;
                                gm_l11 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t74 = gm_l11;
                                        uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                        uint8_t t76 = (t74 < t75);
                                        if (!t76) {
                                            goto gm_lb6;
                                        }
                                        {
                                            void * t77 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                            uint64_t t79 = gm_l11;
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l12), (((uint8_t *)t77) + (uintptr_t)t79 * 40), 40);
                                                    uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 32));
                                                    if (t80) {
                                                        gm_l9 = ((uint8_t)1);
                                                    }
                                                    goto gm_lb9;
                                                }
gm_lb10:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 316, 13);
                                            }
gm_lb9:;
                                        }
gm_lb8:;
                                        uint64_t t81 = gm_l11;
                                        uint64_t t82 = (uint64_t)((uint64_t)t81 + (uint64_t)((uint64_t)1ULL));
                                        gm_l11 = t82;
                                    }
                                }
gm_lb6:;
                                {
                                    {
                                        uint8_t t83 = (uint8_t)((((uint8_t *)&F.l4))[56] != 0);
                                        if (t83) {
                                            goto gm_lb12;
                                        }
                                        gm_l47 = ((uint8_t)0);
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        gm_l47 = ((uint8_t)1);
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 319, 16);
                                }
gm_lb11:;
                                uint8_t t84 = gm_l47;
                                if (t84) {
                                    gm_l46 = ((uint8_t)1);
                                } else {
                                    uint8_t t85 = gm_l9;
                                    gm_l46 = t85;
                                }
                                uint8_t t86 = gm_l46;
                                if (t86) {
                                    {
                                        gm_trqfvmjtt4sij t87;
                                        gm_f_list_epvducg_sso7d0d((void *)&t87, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l13 = t87;
                                    }
                                    void * t88 = gm_l0;
                                    void * t89 = GM_LD(void *, (((uint8_t *)t88) + 680));
                                    uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t88) + 680) + 8));
                                    uint64_t t91 = gm_l7;
                                    uint64_t t92 = (uintptr_t)t91;
                                    uint64_t t93 = (uintptr_t)t90;
                                    if (t92 > t93 || t93 > (uintptr_t)t90) gm_trap_slice(t92, t93, t90, gm_srcpsceljs9unl1, 321, 26);
                                    uint64_t t94 = ((uintptr_t)t90) - (uintptr_t)t91;
                                    gm_b16_8 t95;
                                    GM_ST(void *, (uint8_t *)&t95, (void *)(((uint8_t *)t89 + (uintptr_t)t91 * 40)));
                                    GM_ST(uintptr_t, (uint8_t *)&t95 + 8, (uintptr_t)(t94));
                                    gm_l14 = t95;
                                    gm_l15 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t96 = gm_l15;
                                            uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                            uint8_t t98 = (t96 < t97);
                                            if (!t98) {
                                                goto gm_lb14;
                                            }
                                            {
                                                void * t99 = GM_LD(void *, ((uint8_t *)&gm_l14));
                                                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                                                uint64_t t101 = gm_l15;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l16), (((uint8_t *)t99) + (uintptr_t)t101 * 40), 40);
                                                        void * t102 = (void *)((uint8_t *)&F.l13);
                                                        gm_b16_8 t103 = GM_LD(gm_b16_8, (((uint8_t *)&F.l16) + 16));
                                                        gm_b0_1 t104 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t102, t103);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 321, 17);
                                                }
gm_lb17:;
                                            }
gm_lb16:;
                                            uint64_t t105 = gm_l15;
                                            uint64_t t106 = (uint64_t)((uint64_t)t105 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t106;
                                        }
                                    }
gm_lb14:;
                                    void * t107 = (void *)((uint8_t *)&F.l13);
                                    gm_b16_8 t108 = gm_l3;
                                    gm_b0_1 t109 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t107, t108);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    {
                                        gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                        gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                        gm_b16_8 t112;
                                        GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sdbvaa960ee0f));
                                        GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(4));
                                        gm_b16_8 t113 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t111, t112);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tnpifv20irnph t114;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t114 + 0), t113);
                                        gm_b16_8 t115 = gm_f_format_fnh5q7b_sso7d0d((void *)NULL, cx, NULL, t114);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&t115));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t116);
                                        goto gm_fdone;
                                    }
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
                                ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 313, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t117 = gm_l6;
                uint64_t t118 = (uint64_t)((uint64_t)t117 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t118;
            }
        }
gm_lb1:;
    }
    {
        void * t119 = gm_l0;
        void * t120 = (void *)(((uint8_t *)t119) + 640);
        gm_b16_8 t121 = gm_l1;
        gm_f_deps_of_i4no6j9((void *)&gm_l49, t120, t121);
        {
            {
                uint8_t t122 = (uint8_t)((((uint8_t *)&gm_l49))[40] != 0);
                if (t122) {
                    goto gm_lb20;
                }
                gm_l48 = ((uint8_t)0);
                goto gm_lb19;
            }
gm_lb20:;
            {
                gm_l48 = ((uint8_t)1);
                goto gm_lb19;
            }
gm_lb21:;
            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 328, 8);
        }
gm_lb19:;
        uint8_t t123 = gm_l48;
        if (t123) {
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t124 = gm_l0;
        void * t125 = (void *)(((uint8_t *)t124) + 680);
        gm_b16_8 t126 = gm_l1;
        gm_b16_8 t127 = gm_l3;
        {
            {
                uint8_t t128 = (uint8_t)((((uint8_t *)&F.l4))[56] != 0);
                if (t128) {
                    goto gm_lb23;
                }
                gm_l50 = ((uint8_t)0);
                goto gm_lb22;
            }
gm_lb23:;
            {
                gm_l50 = ((uint8_t)1);
                goto gm_lb22;
            }
gm_lb24:;
            gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 329, 62);
        }
gm_lb22:;
        uint8_t t129 = gm_l50;
        gm_tk9n3vlila9qg t130;
        GM_ST(uint8_t, (uint8_t *)&t130 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t130 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t130 + 36, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 0), t126);
        GM_ST(gm_b16_8, ((uint8_t *)&t130 + 16), t127);
        GM_ST(uint8_t, ((uint8_t *)&t130 + 32), t129);
        gm_b0_1 t131 = gm_f_push_fp6nnvl_sso7d0d((void *)NULL, cx, NULL, t125, &t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t132;
        gm_f_list_0pjrgaq_sso7d0d((void *)&t132, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l17 = t132;
        void * t133 = gm_l2;
        gm_b16_8 t134 = GM_LD(gm_b16_8, (((uint8_t *)t133) + 48));
        gm_l18 = t134;
        gm_l19 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t135 = gm_l19;
                    uint64_t t136 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                    uint8_t t137 = (t135 < t136);
                    if (!t137) {
                        goto gm_lb25;
                    }
                    {
                        {
                            void * t138 = GM_LD(void *, ((uint8_t *)&gm_l18));
                            uint64_t t139 = GM_LD(uint64_t, (((uint8_t *)&gm_l18) + 8));
                            uint64_t t140 = gm_l19;
                            {
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l20), (((uint8_t *)t138) + (uintptr_t)t140 * 128), 128);
                                            {
                                                {
                                                    {
                                                        uint8_t t141 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 24) + 0));
                                                        uint8_t t142 = (uint8_t)(t141 == ((uint8_t)0ULL));
                                                        if (!t142) {
                                                            goto gm_lb31;
                                                        }
                                                        gm_b16_8 t143 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l20) + 24) + 8));
                                                        gm_l21 = t143;
                                                        gm_b16_8 t144 = gm_l1;
                                                        gm_b16_8 t145 = gm_l21;
                                                        gm_b16_8 t146 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t144, t145);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t147 = gm_f_normalize_bch4n2l_sso7d0d((void *)NULL, cx, NULL, t146);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l22 = t147;
                                                        {
                                                            gm_b16_8 t148 = gm_l22;
                                                            gm_f_canonicalize_epo7cln_sso7d0d((void *)&gm_l23, (void *)NULL, cx, NULL, t148);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            {
                                                                uint8_t t149 = (uint8_t)((((uint8_t *)&F.l4))[56] != 0);
                                                                if (!t149) {
                                                                    goto gm_lb33;
                                                                }
                                                                memmove(((uint8_t *)&F.l24), ((uint8_t *)&F.l4), 56);
                                                                {
                                                                    {
                                                                        uint8_t t150 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                                                                        if (!t150) {
                                                                            goto gm_lb35;
                                                                        }
                                                                        gm_b16_8 t151 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                                                                        gm_l25 = t151;
                                                                        gm_b16_8 t152 = gm_l25;
                                                                        gm_b16_8 t153 = GM_LD(gm_b16_8, (((uint8_t *)&F.l24) + 40));
                                                                        uint8_t t154 = gm_f_starts_with_ahdikpt_sso7d0d((void *)NULL, cx, NULL, t152, t153);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        uint8_t t155 = (uint8_t)!t154;
                                                                        if (t155) {
                                                                            gm_b16_8 t156 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                            gm_b16_8 t157 = gm_l3;
                                                                            gm_b16_8 t158 = gm_l21;
                                                                            gm_tfeab279c16rr t159;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t156);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 16), t157);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t159 + 32), t158);
                                                                            gm_b16_8 t160 = gm_f_format_0c1hioc_sso7d0d((void *)NULL, cx, NULL, &t159);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t161);
                                                                            goto gm_fdone;
                                                                        }
                                                                        void * t162 = gm_l0;
                                                                        gm_b16_8 t163 = gm_l25;
                                                                        gm_b0_1 t164 = gm_f_add_scope_tlljgta_sso7d0d((void *)NULL, cx, NULL, t162, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l24)), t163);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        goto gm_lb34;
                                                                    }
gm_lb35:;
                                                                    {
                                                                        gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                        gm_b16_8 t166 = gm_l3;
                                                                        gm_b16_8 t167 = gm_l21;
                                                                        gm_tfeab279c16rr t168;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 0), t165);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 16), t166);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t168 + 32), t167);
                                                                        gm_b16_8 t169 = gm_f_format_o83d7mn_sso7d0d((void *)NULL, cx, NULL, &t168);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&t169));
                                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t170);
                                                                        goto gm_fdone;
                                                                    }
                                                                }
gm_lb34:;
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                        }
gm_lb32:;
                                                        uint8_t t171 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                                                        if (t171) {
                                                            gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                                                            gm_l26 = t172;
                                                        } else {
                                                            gm_b16_8 t173 = gm_l22;
                                                            gm_l26 = t173;
                                                        }
                                                        {
                                                            void * t174 = (void *)((uint8_t *)&F.l17);
                                                            gm_b16_8 t175 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t176 = gm_l26;
                                                            uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 120));
                                                            gm_tk9n3vlila9qg t178;
                                                            GM_ST(uint8_t, (uint8_t *)&t178 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t178 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t178 + 36, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t178 + 0), t175);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t178 + 16), t176);
                                                            GM_ST(uint8_t, ((uint8_t *)&t178 + 32), t177);
                                                            gm_b0_1 t179 = gm_f_push_i535kr1_sso7d0d((void *)NULL, cx, NULL, t174, &t178);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            {
                                                                {
                                                                    {
                                                                        uint8_t t180 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
                                                                        if (t180) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_l51 = ((uint8_t)0);
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                    {
                                                                        gm_l51 = ((uint8_t)1);
                                                                        goto gm_lb38;
                                                                    }
gm_lb40:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 348, 20);
                                                                }
gm_lb38:;
                                                                uint8_t t181 = gm_l51;
                                                                if (!t181) {
                                                                    goto gm_lb37;
                                                                }
                                                                gm_b16_8 t182 = gm_l26;
                                                                gm_b16_8 t183;
                                                                GM_ST(void *, (uint8_t *)&t183, (void *)(gm_se24c7hpp401n));
                                                                GM_ST(uintptr_t, (uint8_t *)&t183 + 8, (uintptr_t)(10));
                                                                gm_b16_8 t184 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t182, t183);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                uint8_t t185 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t184);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                if (!t185) {
                                                                    goto gm_lb37;
                                                                }
                                                                {
                                                                    gm_b16_8 t186 = gm_l26;
                                                                    gm_f_read_manifest_u9uajvn_sso7d0d((void *)&gm_l52, (void *)NULL, cx, NULL, t186);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                uint8_t t187 = (uint8_t)!((((uint8_t *)&gm_l52))[0] != 0);
                                                                if (t187) {
                                                                } else {
                                                                    gm_b16_8 t188 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l52) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t188);
                                                                    goto gm_fdone;
                                                                }
                                                                {
                                                                    memmove(((uint8_t *)&F.l27), (((uint8_t *)&gm_l52) + 8), 320);
                                                                }
                                                                {
                                                                    void * t189 = gm_l0;
                                                                    gm_b16_8 t190 = gm_l26;
                                                                    void * t191 = (void *)((uint8_t *)&F.l27);
                                                                    gm_b16_8 t192 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                    gm_tqa5rsrlv432m t193 = GM_LD(gm_tqa5rsrlv432m, ((uint8_t *)&F.l4));
                                                                    gm_f_walk_59naf6k_sso7d0d((void *)&gm_l53, (void *)NULL, cx, NULL, t189, t190, t191, t192, &t193);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                uint8_t t194 = (uint8_t)!((((uint8_t *)&gm_l53))[0] != 0);
                                                                if (t194) {
                                                                } else {
                                                                    gm_b16_8 t195 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l53) + 8));
                                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                                    ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t195);
                                                                    goto gm_fdone;
                                                                }
                                                                goto gm_lb36;
                                                            }
gm_lb37:;
                                                        }
gm_lb36:;
                                                        goto gm_lb30;
                                                    }
gm_lb31:;
                                                }
                                                {
                                                    {
                                                        uint8_t t196 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 24) + 0));
                                                        uint8_t t197 = (uint8_t)(t196 == ((uint8_t)1ULL));
                                                        if (!t197) {
                                                            goto gm_lb41;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l28), ((((uint8_t *)&F.l20) + 24) + 8), 88);
                                                        }
                                                        {
                                                            gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            gm_b16_8 t199 = gm_f_normalize_url_faghdja(t198);
                                                            gm_th2lqbo77pvsc t200 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l28) + 64));
                                                            GM_ST(gm_b16_8, ((uint8_t *)&F.l29 + 0), t199);
                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l29 + 16), t200);
                                                        }
                                                        {
                                                            void * t201 = gm_l0;
                                                            gm_b16_8 t202 = gm_l3;
                                                            gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            gm_toq2f2q4opoa3 t205 = GM_LD(gm_toq2f2q4opoa3, (((uint8_t *)&F.l28) + 16));
                                                            gm_t2f6hp2vik01f t206;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t206 + 0), t202);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t206 + 16), t203);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t206 + 32), t204);
                                                            GM_ST(gm_toq2f2q4opoa3, ((uint8_t *)&t206 + 48), t205);
                                                            gm_b0_1 t207 = gm_f_add_req_klu87ju_sso7d0d((void *)NULL, cx, NULL, t201, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)), &t206);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t208 = gm_l0;
                                                            gm_t6ok5tvcjc200 t209 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l29));
                                                            gm_f_choose_9ee155u_sso7d0d((void *)&gm_l54, (void *)NULL, cx, NULL, t208, &t209);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t210 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                                                        if (t210) {
                                                        } else {
                                                            gm_b16_8 t211 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l54) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t211);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l30), (((uint8_t *)&gm_l54) + 8), 56);
                                                        }
                                                        {
                                                            void * t212 = gm_l0;
                                                            gm_t6ok5tvcjc200 t213 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l29));
                                                            gm_t8qqrlhb610a2 t214 = GM_LD(gm_t8qqrlhb610a2, ((uint8_t *)&F.l30));
                                                            gm_f_ensure_checkout_hvmsso1_sso7d0d((void *)&gm_l55, (void *)NULL, cx, NULL, t212, &t213, &t214);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t215 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                                                        if (t215) {
                                                        } else {
                                                            gm_b16_8 t216 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t216);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t217 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                                        gm_l31 = t217;
                                                        {
                                                            gm_b16_8 t218 = gm_l31;
                                                            gm_th2lqbo77pvsc t219 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l28) + 64));
                                                            gm_f_subdir_of_gjqk3qb_sso7d0d((void *)&gm_l56, (void *)NULL, cx, NULL, t218, &t219);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t220 = (uint8_t)((((uint8_t *)&gm_l56))[16] != 0);
                                                        if (t220) {
                                                            gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l56));
                                                            gm_l32 = t221;
                                                        } else {
                                                            gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            uint8_t t224 = (uint8_t)(((((uint8_t *)&F.l28) + 64))[16] != 0);
                                                            if (t224) {
                                                                gm_b16_8 t225 = GM_LD(gm_b16_8, (((uint8_t *)&F.l28) + 64));
                                                                gm_l57 = t225;
                                                            } else {
                                                                gm_b16_8 t226;
                                                                GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sr4qbrk6tlgaa));
                                                                GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(0));
                                                                gm_l57 = t226;
                                                            }
                                                            gm_b16_8 t227 = gm_l57;
                                                            gm_tfeab279c16rr t228;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t222);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t223);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t228 + 32), t227);
                                                            gm_b16_8 t229 = gm_f_format_lbar0n6_sso7d0d((void *)NULL, cx, NULL, &t228);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t230);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t231 = gm_l32;
                                                        gm_b16_8 t232;
                                                        GM_ST(void *, (uint8_t *)&t232, (void *)(gm_se24c7hpp401n));
                                                        GM_ST(uintptr_t, (uint8_t *)&t232 + 8, (uintptr_t)(10));
                                                        gm_b16_8 t233 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t231, t232);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t234 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t233);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t235 = (uint8_t)!t234;
                                                        if (t235) {
                                                            gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t237 = GM_LD(gm_b16_8, ((uint8_t *)&F.l28));
                                                            gm_t6j6smj7qoctu t238;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t238 + 0), t236);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t238 + 16), t237);
                                                            gm_b16_8 t239 = gm_f_format_ro2n9te_sso7d0d((void *)NULL, cx, NULL, &t238);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t240 = GM_LD(gm_b16_8, ((uint8_t *)&t239));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t240);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            void * t241 = gm_l0;
                                                            gm_b0_1 t242 = gm_f_record_dep_84vd3la_sso7d0d((void *)NULL, cx, NULL, t241, &(*(gm_tqa5rsrlv432m *)((uint8_t *)&F.l4)), &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t243 = gm_l0;
                                                            gm_b16_8 t244 = gm_l32;
                                                            gm_b0_1 t245 = gm_f_add_scope_tlljgta_sso7d0d((void *)NULL, cx, NULL, t243, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)), t244);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t246 = (void *)((uint8_t *)&F.l17);
                                                            gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t248 = gm_l32;
                                                            uint8_t t249 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 120));
                                                            gm_tk9n3vlila9qg t250;
                                                            GM_ST(uint8_t, (uint8_t *)&t250 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t250 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t250 + 36, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t250 + 0), t247);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t250 + 16), t248);
                                                            GM_ST(uint8_t, ((uint8_t *)&t250 + 32), t249);
                                                            gm_b0_1 t251 = gm_f_push_i535kr1_sso7d0d((void *)NULL, cx, NULL, t246, &t250);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            gm_b16_8 t252 = gm_l32;
                                                            gm_f_read_manifest_u9uajvn_sso7d0d((void *)&gm_l58, (void *)NULL, cx, NULL, t252);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t253 = (uint8_t)!((((uint8_t *)&gm_l58))[0] != 0);
                                                        if (t253) {
                                                        } else {
                                                            gm_b16_8 t254 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l58) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t254);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l33), (((uint8_t *)&gm_l58) + 8), 320);
                                                        }
                                                        {
                                                            {
                                                                uint8_t t255 = (uint8_t)((((uint8_t *)&F.l33))[16] != 0);
                                                                if (!t255) {
                                                                    goto gm_lb43;
                                                                }
                                                                gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&F.l33));
                                                                gm_l34 = t256;
                                                                void * t257 = gm_l0;
                                                                void * t258 = (void *)(((uint8_t *)t257) + 552);
                                                                gm_b16_8 t259 = gm_l34;
                                                                gm_b0_1 t260 = gm_f_put_1jc6f83_sso7d0d((void *)NULL, cx, NULL, t258, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l29)), t259);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb42;
                                                            }
gm_lb43:;
                                                        }
gm_lb42:;
                                                        {
                                                            void * t261 = gm_l0;
                                                            gm_b16_8 t262 = gm_l32;
                                                            void * t263 = (void *)((uint8_t *)&F.l33);
                                                            gm_b16_8 t264 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t265 = gm_l31;
                                                            gm_t6ok5tvcjc200 t266 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l29));
                                                            gm_tbqru6ibafrpr t267;
                                                            GM_ST(gm_t6ok5tvcjc200, ((uint8_t *)&t267 + 0), t266);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t267 + 40), t265);
                                                            gm_tqa5rsrlv432m t268;
                                                            GM_ST(uint8_t, (uint8_t *)&t268 + 57, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t268 + 58, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t268 + 60, 0);
                                                            GM_ST(gm_tbqru6ibafrpr, ((uint8_t *)&t268), t267);
                                                            ((uint8_t *)&t268)[56] = 1;
                                                            gm_f_walk_59naf6k_sso7d0d((void *)&gm_l59, (void *)NULL, cx, NULL, t261, t262, t263, t264, &t268);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t269 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                                                        if (t269) {
                                                        } else {
                                                            gm_b16_8 t270 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l59) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t270);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb30;
                                                    }
gm_lb41:;
                                                }
                                                {
                                                    {
                                                        uint8_t t271 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 24) + 0));
                                                        uint8_t t272 = (uint8_t)(t271 == ((uint8_t)2ULL));
                                                        if (!t272) {
                                                            goto gm_lb44;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l35), ((((uint8_t *)&F.l20) + 24) + 8), 64);
                                                        }
                                                        {
                                                            void * t273 = gm_l0;
                                                            gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_tt008mgut8glb t275 = GM_LD(gm_tt008mgut8glb, ((uint8_t *)&F.l35));
                                                            gm_f_ensure_archive_70kh53q_sso7d0d((void *)&gm_l60, (void *)NULL, cx, NULL, t273, t274, &t275);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t276 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                                                        if (t276) {
                                                        } else {
                                                            gm_b16_8 t277 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t277);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l36), (((uint8_t *)&gm_l60) + 8), 48);
                                                        }
                                                        {
                                                            gm_b16_8 t278 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                            gm_tnpifv20irnph t279;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t278);
                                                            gm_b16_8 t280 = gm_f_format_s20j3pl_sso7d0d((void *)NULL, cx, NULL, t279);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                                                            gm_th2lqbo77pvsc t282 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l35) + 40));
                                                            GM_ST(gm_b16_8, ((uint8_t *)&F.l37 + 0), t281);
                                                            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l37 + 16), t282);
                                                        }
                                                        gm_b16_8 t283 = GM_LD(gm_b16_8, (((uint8_t *)&F.l36) + 32));
                                                        gm_l38 = t283;
                                                        {
                                                            gm_b16_8 t284 = gm_l38;
                                                            gm_th2lqbo77pvsc t285 = GM_LD(gm_th2lqbo77pvsc, (((uint8_t *)&F.l35) + 40));
                                                            gm_f_subdir_of_gjqk3qb_sso7d0d((void *)&gm_l61, (void *)NULL, cx, NULL, t284, &t285);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t286 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                                                        if (t286) {
                                                            gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                                                            gm_l39 = t287;
                                                        } else {
                                                            gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t289 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                            uint8_t t290 = (uint8_t)(((((uint8_t *)&F.l35) + 40))[16] != 0);
                                                            if (t290) {
                                                                gm_b16_8 t291 = GM_LD(gm_b16_8, (((uint8_t *)&F.l35) + 40));
                                                                gm_l62 = t291;
                                                            } else {
                                                                gm_b16_8 t292;
                                                                GM_ST(void *, (uint8_t *)&t292, (void *)(gm_sr4qbrk6tlgaa));
                                                                GM_ST(uintptr_t, (uint8_t *)&t292 + 8, (uintptr_t)(0));
                                                                gm_l62 = t292;
                                                            }
                                                            gm_b16_8 t293 = gm_l62;
                                                            gm_tfeab279c16rr t294;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t294 + 0), t288);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t294 + 16), t289);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t294 + 32), t293);
                                                            gm_b16_8 t295 = gm_f_format_lbar0n6_sso7d0d((void *)NULL, cx, NULL, &t294);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t296 = GM_LD(gm_b16_8, ((uint8_t *)&t295));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t296);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t297 = gm_l39;
                                                        gm_b16_8 t298;
                                                        GM_ST(void *, (uint8_t *)&t298, (void *)(gm_se24c7hpp401n));
                                                        GM_ST(uintptr_t, (uint8_t *)&t298 + 8, (uintptr_t)(10));
                                                        gm_b16_8 t299 = gm_f_join_sb1m5es_sso7d0d((void *)NULL, cx, NULL, t297, t298);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t300 = gm_f_is_file_0k0up67((void *)NULL, cx, NULL, t299);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        uint8_t t301 = (uint8_t)!t300;
                                                        if (t301) {
                                                            gm_b16_8 t302 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&F.l35));
                                                            gm_t6j6smj7qoctu t304;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t304 + 0), t302);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t304 + 16), t303);
                                                            gm_b16_8 t305 = gm_f_format_ro2n9te_sso7d0d((void *)NULL, cx, NULL, &t304);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t306 = GM_LD(gm_b16_8, ((uint8_t *)&t305));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t306);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            void * t307 = gm_l0;
                                                            gm_b0_1 t308 = gm_f_record_dep_84vd3la_sso7d0d((void *)NULL, cx, NULL, t307, &(*(gm_tqa5rsrlv432m *)((uint8_t *)&F.l4)), &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t309 = gm_l0;
                                                            gm_b16_8 t310 = gm_l39;
                                                            gm_b0_1 t311 = gm_f_add_scope_tlljgta_sso7d0d((void *)NULL, cx, NULL, t309, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)), t310);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t312 = (void *)((uint8_t *)&F.l17);
                                                            gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t314 = gm_l39;
                                                            uint8_t t315 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 120));
                                                            gm_tk9n3vlila9qg t316;
                                                            GM_ST(uint8_t, (uint8_t *)&t316 + 33, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t316 + 34, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t316 + 36, 0);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t316 + 0), t313);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t316 + 16), t314);
                                                            GM_ST(uint8_t, ((uint8_t *)&t316 + 32), t315);
                                                            gm_b0_1 t317 = gm_f_push_i535kr1_sso7d0d((void *)NULL, cx, NULL, t312, &t316);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            gm_b16_8 t318 = gm_l39;
                                                            gm_f_read_manifest_u9uajvn_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, t318);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t319 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                                        if (t319) {
                                                        } else {
                                                            gm_b16_8 t320 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l63) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t320);
                                                            goto gm_fdone;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l40), (((uint8_t *)&gm_l63) + 8), 320);
                                                        }
                                                        {
                                                            void * t321 = gm_l0;
                                                            void * t322 = (void *)(((uint8_t *)t321) + 552);
                                                            uint8_t t323 = (uint8_t)((((uint8_t *)&F.l40))[16] != 0);
                                                            gm_t6ok5tvcjc200 t324 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l37));
                                                            if (t323) {
                                                                gm_b16_8 t325 = GM_LD(gm_b16_8, ((uint8_t *)&F.l40));
                                                                gm_l64 = t325;
                                                            } else {
                                                                gm_b16_8 t326 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                                gm_l64 = t326;
                                                            }
                                                            gm_b16_8 t327 = gm_l64;
                                                            gm_b0_1 t328 = gm_f_put_1jc6f83_sso7d0d((void *)NULL, cx, NULL, t322, &t324, t327);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t329 = gm_l0;
                                                        void * t330 = (void *)(((uint8_t *)t329) + 272);
                                                        gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                        gm_b0_1 t332 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t330, t331);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l41 = ((uint8_t)0);
                                                        void * t333 = gm_l0;
                                                        gm_b16_8 t334 = GM_LD(gm_b16_8, (((uint8_t *)t333) + 392));
                                                        gm_l42 = t334;
                                                        gm_l43 = ((uint64_t)0ULL);
                                                        {
                                                            for (;;) {
                                                                uint64_t t335 = gm_l43;
                                                                uint64_t t336 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                uint8_t t337 = (t335 < t336);
                                                                if (!t337) {
                                                                    goto gm_lb45;
                                                                }
                                                                {
                                                                    void * t338 = GM_LD(void *, ((uint8_t *)&gm_l42));
                                                                    uint64_t t339 = GM_LD(uint64_t, (((uint8_t *)&gm_l42) + 8));
                                                                    uint64_t t340 = gm_l43;
                                                                    {
                                                                        {
                                                                            {
                                                                                memmove(((uint8_t *)&F.l44), (((uint8_t *)t338) + (uintptr_t)t340 * 40), 40);
                                                                            }
                                                                            {
                                                                                uint8_t t341 = gm_f_key_equal_n71njnf(&(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l44)), &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)));
                                                                                if (t341) {
                                                                                    gm_l41 = ((uint8_t)1);
                                                                                }
                                                                            }
                                                                            goto gm_lb48;
                                                                        }
gm_lb49:;
                                                                        gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 388, 17);
                                                                    }
gm_lb48:;
                                                                }
gm_lb47:;
                                                                uint64_t t342 = gm_l43;
                                                                uint64_t t343 = (uint64_t)((uint64_t)t342 + (uint64_t)((uint64_t)1ULL));
                                                                gm_l43 = t343;
                                                            }
                                                        }
gm_lb45:;
                                                        uint8_t t344 = gm_l41;
                                                        uint8_t t345 = (uint8_t)!t344;
                                                        if (t345) {
                                                            void * t346 = gm_l0;
                                                            void * t347 = (void *)(((uint8_t *)t346) + 392);
                                                            gm_b0_1 t348 = gm_f_push_d61dqrj_2_sso7d0d((void *)NULL, cx, NULL, t347, &(*(gm_t6ok5tvcjc200 *)((uint8_t *)&F.l37)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        {
                                                            void * t349 = gm_l0;
                                                            gm_b16_8 t350 = gm_l39;
                                                            void * t351 = (void *)((uint8_t *)&F.l40);
                                                            gm_b16_8 t352 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                                                            gm_b16_8 t353 = gm_l38;
                                                            gm_t6ok5tvcjc200 t354 = GM_LD(gm_t6ok5tvcjc200, ((uint8_t *)&F.l37));
                                                            gm_tbqru6ibafrpr t355;
                                                            GM_ST(gm_t6ok5tvcjc200, ((uint8_t *)&t355 + 0), t354);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t355 + 40), t353);
                                                            gm_tqa5rsrlv432m t356;
                                                            GM_ST(uint8_t, (uint8_t *)&t356 + 57, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t356 + 58, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t356 + 60, 0);
                                                            GM_ST(gm_tbqru6ibafrpr, ((uint8_t *)&t356), t355);
                                                            ((uint8_t *)&t356)[56] = 1;
                                                            gm_f_walk_59naf6k_sso7d0d((void *)&gm_l65, (void *)NULL, cx, NULL, t349, t350, t351, t352, &t356);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t357 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                                        if (t357) {
                                                        } else {
                                                            gm_b16_8 t358 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l65) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 1;
                                                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), t358);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb30;
                                                    }
gm_lb44:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 332, 9);
                                                }
                                            }
gm_lb30:;
                                        }
                                        {
                                            goto gm_lb28;
                                        }
                                    }
gm_lb29:;
                                }
                                {
                                    gm_trap("no match arm matched the scrutinee", gm_srcpsceljs9unl1, 331, 5);
                                }
                            }
gm_lb28:;
                        }
                    }
gm_lb27:;
                }
                {
                    uint64_t t359 = gm_l19;
                    uint64_t t360 = (uint64_t)((uint64_t)t359 + (uint64_t)((uint64_t)1ULL));
                    gm_l19 = t360;
                }
            }
        }
gm_lb25:;
    }
    {
        void * t361 = gm_l0;
        void * t362 = (void *)(((uint8_t *)t361) + 680);
        gm_ta2tdjm589013 t363;
        gm_f_pop_rnfkbb9((void *)&t363, t362);
        void * t364 = gm_l0;
        void * t365 = (void *)(((uint8_t *)t364) + 640);
        gm_b16_8 t366 = gm_l1;
        gm_trqfvmjtt4sij t367 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l17));
        gm_tl7hpf5nlilqq t368;
        GM_ST(gm_b16_8, ((uint8_t *)&t368 + 0), t366);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t368 + 16), t367);
        gm_b0_1 t369 = gm_f_push_7mbittu_sso7d0d((void *)NULL, cx, NULL, t365, &t368);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tl572d7579hns *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
