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
typedef struct gm_cs3cuou245tr5f { _Bool f0; _Bool f1; _Bool f2; } gm_cs3cuou245tr5f;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cspi4h2fe0a_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k5e1r4pi5oj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcste4ph7lc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kepdq5hb5it_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh5ac5o2472_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kivb8gh6mgo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjnscs7ovli_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqg9ikmft3b_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kqhkg2473ub_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksu360ln67n_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
_Static_assert(sizeof(gm_cs3cuou245tr5f) == 3 && _Alignof(gm_cs3cuou245tr5f) == 1 && offsetof(gm_cs3cuou245tr5f, f0) == 0 && offsetof(gm_cs3cuou245tr5f, f1) == 1 && offsetof(gm_cs3cuou245tr5f, f2) == 2, "layout of `Restr`");
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tl874t2atnlh3 v1; } f1; } gm_t0u0j6voh3loe;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; gm_t9qkh0rsooc8d f3; gm_t9qkh0rsooc8d f4; gm_t9qkh0rsooc8d f5; } gm_t9rbkbpjtolar;
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { void * f0; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tiacef8jroje2;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { gm_b16_8 f0; void * f1; void * f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tndsf0a4f4lj0;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v1; } f1; } gm_tt7ek1a8bopcl;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t0u0j6voh3loe) == 16 && _Alignof(gm_t0u0j6voh3loe) == 4 && offsetof(gm_t0u0j6voh3loe, f0) == 0 && offsetof(gm_t0u0j6voh3loe, f1) == 4, "layout of `Abort!Span`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v1; } f1; } gm_t4jn8fl3lmk5k;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t9rbkbpjtolar) == 6 && _Alignof(gm_t9rbkbpjtolar) == 1 && offsetof(gm_t9rbkbpjtolar, f0) == 0 && offsetof(gm_t9rbkbpjtolar, f1) == 1 && offsetof(gm_t9rbkbpjtolar, f2) == 2 && offsetof(gm_t9rbkbpjtolar, f3) == 3 && offsetof(gm_t9rbkbpjtolar, f4) == 4 && offsetof(gm_t9rbkbpjtolar, f5) == 5, "layout of `(Keyword, Keyword, Keyword, Keyword, Keyword, Keyword)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tv2uf4leil5hq v1; } f1; } gm_ta8qa3lgiolvh;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_b16_8 f0; gm_tv2uf4leil5hq f1; } gm_taiafe1jasg4m;
typedef struct { gm_tndsf0a4f4lj0 f0; uint8_t f1; uint8_t pe[7]; } gm_taotsjen1vpbb;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; void * v1; } f1; } gm_tapdr2ag17fh7;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_t08olq97rscn3 f0; gm_t79rbdv4rafe5 f1; } gm_tcuumjkg5eni6;
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_th2lqbo77pvsc v1; } f1; } gm_thk954m1ol1ig;
_Static_assert(sizeof(gm_tiacef8jroje2) == 40 && _Alignof(gm_tiacef8jroje2) == 8 && offsetof(gm_tiacef8jroje2, f0) == 0 && offsetof(gm_tiacef8jroje2, f1) == 8 && offsetof(gm_tiacef8jroje2, f2) == 24, "layout of `MatchExpr`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { uint8_t f0; union { gm_ts6oqppjh0ba3 v0; } f1; } gm_tjsp7bhdn2e8j;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tndsf0a4f4lj0) == 48 && _Alignof(gm_tndsf0a4f4lj0) == 8 && offsetof(gm_tndsf0a4f4lj0, f0) == 0 && offsetof(gm_tndsf0a4f4lj0, f1) == 16 && offsetof(gm_tndsf0a4f4lj0, f2) == 24 && offsetof(gm_tndsf0a4f4lj0, f3) == 32, "layout of `Arm`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v1; } f1; } gm_toc4mrkn2e7o9;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { gm_t08olq97rscn3 f0; void * f1; } gm_ts686ckv8ehm2;
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt7ek1a8bopcl) == 24 && _Alignof(gm_tt7ek1a8bopcl) == 8 && offsetof(gm_tt7ek1a8bopcl, f0) == 0 && offsetof(gm_tt7ek1a8bopcl, f1) == 8, "layout of `Abort![]Attribute`");
typedef struct { gm_b16_8 f0; gm_t08olq97rscn3 f1; } gm_tttd8uv612cnc;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { gm_t1s75i08qtptd f0; gm_b16_8 f1; void * f2; gm_t79rbdv4rafe5 f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_t0l6vh8eupt26;
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; } gm_t41cj6gvba3r8;
typedef struct { gm_t1s75i08qtptd f0; gm_t08olq97rscn3 f1; gm_t79rbdv4rafe5 f2; } gm_t43d6nbdfap6p;
typedef struct { gm_b16_8 f0; gm_tjsp7bhdn2e8j f1; uint8_t p2[5]; void * f2; } gm_t4d1qrgh0vnq1;
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4jn8fl3lmk5k) == 40 && _Alignof(gm_t4jn8fl3lmk5k) == 8 && offsetof(gm_t4jn8fl3lmk5k, f0) == 0 && offsetof(gm_t4jn8fl3lmk5k, f1) == 8, "layout of `Abort!Ident`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
typedef struct { gm_tjsp7bhdn2e8j f0; uint8_t f1; } gm_t6k157sild47t;
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; } gm_t72hb7duiv9b4;
typedef struct { gm_t1s75i08qtptd f0; gm_b16_8 f1; gm_b16_8 f2; void * f3; gm_t79rbdv4rafe5 f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_t7tp6v3a0729r;
_Static_assert(sizeof(gm_ta8qa3lgiolvh) == 72 && _Alignof(gm_ta8qa3lgiolvh) == 8 && offsetof(gm_ta8qa3lgiolvh, f0) == 0 && offsetof(gm_ta8qa3lgiolvh, f1) == 8, "layout of `Abort!Binding`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taotsjen1vpbb v1; } f1; } gm_tad5e93bv0e6n;
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_taiafe1jasg4m) == 80 && _Alignof(gm_taiafe1jasg4m) == 8 && offsetof(gm_taiafe1jasg4m, f0) == 0 && offsetof(gm_taiafe1jasg4m, f1) == 16, "layout of `(attrs: []Attribute, binding: Binding)`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_t3fcbuehh3bs2 f1; gm_t3fcbuehh3bs2 f2; gm_t3fcbuehh3bs2 f3; gm_t3fcbuehh3bs2 f4; } gm_tak1k6bk5qcen;
_Static_assert(sizeof(gm_taotsjen1vpbb) == 56 && _Alignof(gm_taotsjen1vpbb) == 8 && offsetof(gm_taotsjen1vpbb, f0) == 0 && offsetof(gm_taotsjen1vpbb, f1) == 48, "layout of `ParsedArm`");
_Static_assert(sizeof(gm_tapdr2ag17fh7) == 48 && _Alignof(gm_tapdr2ag17fh7) == 8 && offsetof(gm_tapdr2ag17fh7, f0) == 0 && offsetof(gm_tapdr2ag17fh7, f1) == 8, "layout of `WhenElse`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tttd8uv612cnc v1; } f1; } gm_tb74r8q5tp5pa;
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tcuumjkg5eni6) == 72 && _Alignof(gm_tcuumjkg5eni6) == 8 && offsetof(gm_tcuumjkg5eni6, f0) == 0 && offsetof(gm_tcuumjkg5eni6, f1) == 32, "layout of `IfBranch`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_thk954m1ol1ig) == 32 && _Alignof(gm_thk954m1ol1ig) == 8 && offsetof(gm_thk954m1ol1ig, f0) == 0 && offsetof(gm_thk954m1ol1ig, f1) == 8, "layout of `Abort!CallArgs`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjsp7bhdn2e8j) == 3 && _Alignof(gm_tjsp7bhdn2e8j) == 1 && offsetof(gm_tjsp7bhdn2e8j, f0) == 0 && offsetof(gm_tjsp7bhdn2e8j, f1) == 1, "layout of `AssignOp`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
_Static_assert(sizeof(gm_toc4mrkn2e7o9) == 48 && _Alignof(gm_toc4mrkn2e7o9) == 8 && offsetof(gm_toc4mrkn2e7o9, f0) == 0 && offsetof(gm_toc4mrkn2e7o9, f1) == 8, "layout of `Abort!Block`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
_Static_assert(sizeof(gm_ts686ckv8ehm2) == 40 && _Alignof(gm_ts686ckv8ehm2) == 8 && offsetof(gm_ts686ckv8ehm2, f0) == 0 && offsetof(gm_ts686ckv8ehm2, f1) == 32, "layout of `(name: Ident, ty: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; gm_ts686ckv8ehm2 v1; } f1; } gm_ttja7ii61nila;
typedef struct { gm_tapdr2ag17fh7 f0; uint8_t f1; uint8_t pe[7]; } gm_ttrm2ubqha4nn;
_Static_assert(sizeof(gm_tttd8uv612cnc) == 48 && _Alignof(gm_tttd8uv612cnc) == 8 && offsetof(gm_tttd8uv612cnc, f0) == 0 && offsetof(gm_tttd8uv612cnc, f1) == 16, "layout of `ParsedCond`");
_Static_assert(sizeof(gm_t0l6vh8eupt26) == 120 && _Alignof(gm_t0l6vh8eupt26) == 8 && offsetof(gm_t0l6vh8eupt26, f0) == 0 && offsetof(gm_t0l6vh8eupt26, f1) == 40 && offsetof(gm_t0l6vh8eupt26, f2) == 56 && offsetof(gm_t0l6vh8eupt26, f3) == 64 && offsetof(gm_t0l6vh8eupt26, f4) == 104, "layout of `ForExpr`");
_Static_assert(sizeof(gm_t41cj6gvba3r8) == 96 && _Alignof(gm_t41cj6gvba3r8) == 8 && offsetof(gm_t41cj6gvba3r8, f0) == 0 && offsetof(gm_t41cj6gvba3r8, f1) == 32 && offsetof(gm_t41cj6gvba3r8, f2) == 64, "layout of `(TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_t43d6nbdfap6p) == 112 && _Alignof(gm_t43d6nbdfap6p) == 8 && offsetof(gm_t43d6nbdfap6p, f0) == 0 && offsetof(gm_t43d6nbdfap6p, f1) == 40 && offsetof(gm_t43d6nbdfap6p, f2) == 72, "layout of `WhileStmt`");
_Static_assert(sizeof(gm_t4d1qrgh0vnq1) == 32 && _Alignof(gm_t4d1qrgh0vnq1) == 8 && offsetof(gm_t4d1qrgh0vnq1, f0) == 0 && offsetof(gm_t4d1qrgh0vnq1, f1) == 16 && offsetof(gm_t4d1qrgh0vnq1, f2) == 24, "layout of `(places: []Expr, op: AssignOp, value: ^Expr)`");
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t6k157sild47t) == 4 && _Alignof(gm_t6k157sild47t) == 1 && offsetof(gm_t6k157sild47t, f0) == 0 && offsetof(gm_t6k157sild47t, f1) == 3, "layout of `?AssignOp`");
_Static_assert(sizeof(gm_t72hb7duiv9b4) == 128 && _Alignof(gm_t72hb7duiv9b4) == 8 && offsetof(gm_t72hb7duiv9b4, f0) == 0 && offsetof(gm_t72hb7duiv9b4, f1) == 32 && offsetof(gm_t72hb7duiv9b4, f2) == 64 && offsetof(gm_t72hb7duiv9b4, f3) == 96, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_t7tp6v3a0729r) == 136 && _Alignof(gm_t7tp6v3a0729r) == 8 && offsetof(gm_t7tp6v3a0729r, f0) == 0 && offsetof(gm_t7tp6v3a0729r, f1) == 40 && offsetof(gm_t7tp6v3a0729r, f2) == 56 && offsetof(gm_t7tp6v3a0729r, f3) == 72 && offsetof(gm_t7tp6v3a0729r, f4) == 80 && offsetof(gm_t7tp6v3a0729r, f5) == 120, "layout of `WithExpr`");
typedef struct { gm_ttja7ii61nila f0; uint8_t f1; uint8_t pe[7]; } gm_t9t5bnrf784qu;
_Static_assert(sizeof(gm_tad5e93bv0e6n) == 64 && _Alignof(gm_tad5e93bv0e6n) == 8 && offsetof(gm_tad5e93bv0e6n, f0) == 0 && offsetof(gm_tad5e93bv0e6n, f1) == 8, "layout of `Abort!ParsedArm`");
_Static_assert(sizeof(gm_tak1k6bk5qcen) == 160 && _Alignof(gm_tak1k6bk5qcen) == 8 && offsetof(gm_tak1k6bk5qcen, f0) == 0 && offsetof(gm_tak1k6bk5qcen, f1) == 32 && offsetof(gm_tak1k6bk5qcen, f2) == 64 && offsetof(gm_tak1k6bk5qcen, f3) == 96 && offsetof(gm_tak1k6bk5qcen, f4) == 128, "layout of `(TokenKind, TokenKind, TokenKind, TokenKind, TokenKind)`");
_Static_assert(sizeof(gm_tb74r8q5tp5pa) == 56 && _Alignof(gm_tb74r8q5tp5pa) == 8 && offsetof(gm_tb74r8q5tp5pa, f0) == 0 && offsetof(gm_tb74r8q5tp5pa, f1) == 8, "layout of `Abort!ParsedCond`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
typedef struct { void * f0; gm_t79rbdv4rafe5 f1; gm_ttrm2ubqha4nn f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_tt2g4r14evejs;
_Static_assert(sizeof(gm_ttja7ii61nila) == 48 && _Alignof(gm_ttja7ii61nila) == 8 && offsetof(gm_ttja7ii61nila, f0) == 0 && offsetof(gm_ttja7ii61nila, f1) == 8, "layout of `IfElse`");
_Static_assert(sizeof(gm_ttrm2ubqha4nn) == 56 && _Alignof(gm_ttrm2ubqha4nn) == 8 && offsetof(gm_ttrm2ubqha4nn, f0) == 0 && offsetof(gm_ttrm2ubqha4nn, f1) == 48, "layout of `?WhenElse`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tt2g4r14evejs v1; } f1; } gm_t5q7g12jsm3oo;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
typedef struct { gm_b16_8 f0; gm_t9t5bnrf784qu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t99g4dkn8rrfb;
_Static_assert(sizeof(gm_t9t5bnrf784qu) == 56 && _Alignof(gm_t9t5bnrf784qu) == 8 && offsetof(gm_t9t5bnrf784qu, f0) == 0 && offsetof(gm_t9t5bnrf784qu, f1) == 48, "layout of `?IfElse`");
typedef struct { gm_t1s75i08qtptd f0; gm_tchftectkig9o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tadebv0hfcfqk;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
typedef struct { gm_tchftectkig9o f0; void * f1; } gm_tcjm0mtpapvvu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tchftectkig9o v1; } f1; } gm_tdr614s65srq8;
typedef struct { gm_tchftectkig9o f0; void * f1; void * f2; } gm_te9h6095edflt;
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_tchftectkig9o f0; void * f1; gm_t9qkh0rsooc8d f2; uint8_t p3[7]; void * f3; } gm_tjq46te6nlq77;
_Static_assert(sizeof(gm_tt2g4r14evejs) == 120 && _Alignof(gm_tt2g4r14evejs) == 8 && offsetof(gm_tt2g4r14evejs, f0) == 0 && offsetof(gm_tt2g4r14evejs, f1) == 8 && offsetof(gm_tt2g4r14evejs, f2) == 48 && offsetof(gm_tt2g4r14evejs, f3) == 104, "layout of `WhenStmt`");
typedef struct { gm_tchftectkig9o f0; uint8_t f1; uint8_t pe[7]; } gm_tvsta7bc9agmp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v1; } f1; } gm_t5asan7c3lidi;
_Static_assert(sizeof(gm_t5q7g12jsm3oo) == 128 && _Alignof(gm_t5q7g12jsm3oo) == 8 && offsetof(gm_t5q7g12jsm3oo, f0) == 0 && offsetof(gm_t5q7g12jsm3oo, f1) == 8, "layout of `Abort!WhenStmt`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t1s75i08qtptd f0; gm_t5si4verbkncp f1; uint8_t f2; uint8_t pe[7]; } gm_t73fjcitlc1g0;
_Static_assert(sizeof(gm_t99g4dkn8rrfb) == 88 && _Alignof(gm_t99g4dkn8rrfb) == 8 && offsetof(gm_t99g4dkn8rrfb, f0) == 0 && offsetof(gm_t99g4dkn8rrfb, f1) == 16 && offsetof(gm_t99g4dkn8rrfb, f2) == 72, "layout of `IfExpr`");
_Static_assert(sizeof(gm_tadebv0hfcfqk) == 120 && _Alignof(gm_tadebv0hfcfqk) == 8 && offsetof(gm_tadebv0hfcfqk, f0) == 0 && offsetof(gm_tadebv0hfcfqk, f1) == 40 && offsetof(gm_tadebv0hfcfqk, f2) == 104, "layout of `PatArg`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_taiafe1jasg4m v0; gm_t4d1qrgh0vnq1 v1; void * v2; gm_tgtub0v94d5u5 v3; void * v4; gm_t43d6nbdfap6p v5; gm_tjq46te6nlq77 v6; gm_te9h6095edflt v7; gm_t79rbdv4rafe5 v8; } f1; } gm_tafvjh6cpln4f;
_Static_assert(sizeof(gm_tcjm0mtpapvvu) == 72 && _Alignof(gm_tcjm0mtpapvvu) == 8 && offsetof(gm_tcjm0mtpapvvu, f0) == 0 && offsetof(gm_tcjm0mtpapvvu, f1) == 64, "layout of `(pat: Pattern, value: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcjm0mtpapvvu v0; void * v1; } f1; } gm_tdbtfpmsagqs6;
_Static_assert(sizeof(gm_tdr614s65srq8) == 72 && _Alignof(gm_tdr614s65srq8) == 8 && offsetof(gm_tdr614s65srq8, f0) == 0 && offsetof(gm_tdr614s65srq8, f1) == 8, "layout of `Abort!Pattern`");
_Static_assert(sizeof(gm_te9h6095edflt) == 80 && _Alignof(gm_te9h6095edflt) == 8 && offsetof(gm_te9h6095edflt, f0) == 0 && offsetof(gm_te9h6095edflt, f1) == 64 && offsetof(gm_te9h6095edflt, f2) == 72, "layout of `(pat: Pattern, value: ^Expr, fallback: ^Expr)`");
_Static_assert(sizeof(gm_tjq46te6nlq77) == 88 && _Alignof(gm_tjq46te6nlq77) == 8 && offsetof(gm_tjq46te6nlq77, f0) == 0 && offsetof(gm_tjq46te6nlq77, f1) == 64 && offsetof(gm_tjq46te6nlq77, f2) == 72 && offsetof(gm_tjq46te6nlq77, f3) == 80, "layout of `PatBinding`");
_Static_assert(sizeof(gm_tvsta7bc9agmp) == 72 && _Alignof(gm_tvsta7bc9agmp) == 8 && offsetof(gm_tvsta7bc9agmp, f0) == 0 && offsetof(gm_tvsta7bc9agmp, f1) == 64, "layout of `?Pattern`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tafvjh6cpln4f v1; } f1; } gm_t2r7ck70p94ua;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tafvjh6cpln4f f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t3u9fpb8pe342;
_Static_assert(sizeof(gm_t5asan7c3lidi) == 104 && _Alignof(gm_t5asan7c3lidi) == 8 && offsetof(gm_t5asan7c3lidi, f0) == 0 && offsetof(gm_t5asan7c3lidi, f1) == 8, "layout of `Abort!Expr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tdbtfpmsagqs6 v1; } f1; } gm_t5uop15rhathn;
_Static_assert(sizeof(gm_t73fjcitlc1g0) == 144 && _Alignof(gm_t73fjcitlc1g0) == 8 && offsetof(gm_t73fjcitlc1g0, f0) == 0 && offsetof(gm_t73fjcitlc1g0, f1) == 40 && offsetof(gm_t73fjcitlc1g0, f2) == 136, "layout of `TupleElem`");
_Static_assert(sizeof(gm_tafvjh6cpln4f) == 120 && _Alignof(gm_tafvjh6cpln4f) == 8 && offsetof(gm_tafvjh6cpln4f, f0) == 0 && offsetof(gm_tafvjh6cpln4f, f1) == 8, "layout of `StmtKind`");
_Static_assert(sizeof(gm_tdbtfpmsagqs6) == 80 && _Alignof(gm_tdbtfpmsagqs6) == 8 && offsetof(gm_tdbtfpmsagqs6, f0) == 0 && offsetof(gm_tdbtfpmsagqs6, f1) == 8, "layout of `CondPart`");
typedef struct { gm_tafvjh6cpln4f f0; uint8_t f1; uint8_t pe[7]; } gm_th4q2t8eg7knd;
_Static_assert(sizeof(gm_t2r7ck70p94ua) == 128 && _Alignof(gm_t2r7ck70p94ua) == 8 && offsetof(gm_t2r7ck70p94ua, f0) == 0 && offsetof(gm_t2r7ck70p94ua, f1) == 8, "layout of `Abort!StmtKind`");
_Static_assert(sizeof(gm_t3u9fpb8pe342) == 144 && _Alignof(gm_t3u9fpb8pe342) == 8 && offsetof(gm_t3u9fpb8pe342, f0) == 0 && offsetof(gm_t3u9fpb8pe342, f1) == 8 && offsetof(gm_t3u9fpb8pe342, f2) == 128, "layout of `Stmt`");
_Static_assert(sizeof(gm_t5uop15rhathn) == 88 && _Alignof(gm_t5uop15rhathn) == 8 && offsetof(gm_t5uop15rhathn, f0) == 0 && offsetof(gm_t5uop15rhathn, f1) == 8, "layout of `Abort!CondPart`");
_Static_assert(sizeof(gm_th4q2t8eg7knd) == 128 && _Alignof(gm_th4q2t8eg7knd) == 8 && offsetof(gm_th4q2t8eg7knd, f0) == 0 && offsetof(gm_th4q2t8eg7knd, f1) == 120, "layout of `?StmtKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t3u9fpb8pe342 v1; } f1; } gm_toubi40nq8q34;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_th4q2t8eg7knd v1; } f1; } gm_tsb0jkvp3a17g;
_Static_assert(sizeof(gm_toubi40nq8q34) == 152 && _Alignof(gm_toubi40nq8q34) == 8 && offsetof(gm_toubi40nq8q34, f0) == 0 && offsetof(gm_toubi40nq8q34, f1) == 8, "layout of `Abort!Stmt`");
_Static_assert(sizeof(gm_tsb0jkvp3a17g) == 136 && _Alignof(gm_tsb0jkvp3a17g) == 8 && offsetof(gm_tsb0jkvp3a17g, f0) == 0 && offsetof(gm_tsb0jkvp3a17g, f1) == 8, "layout of `Abort!?StmtKind`");
struct gm_fr_assign_op_0s1u8tb {
    gm_frame h;
    gm_t6k157sild47t ret;
};
struct gm_fr_at_54906rm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_eof_ebcpkv0 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_kw_p0r3sr9 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_word_18dnh5f {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_attributed_binding_ahead_k9noef4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_binding_ahead_cjedtav {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_block_of_svjcjuv {
    gm_frame h;
    gm_t5si4verbkncp l1; /* e */
    gm_t79rbdv4rafe5 l2; /* b */
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_t79rbdv4rafe5 ret;
};
struct gm_fr_box_j4urmed {
    gm_frame h;
    gm_t5si4verbkncp l0; /* e */
    void * ret;
};
struct gm_fr_bump_q2i40re {
    gm_frame h;
    gm_tm4pc0emhrv1g l1; /* t */
    gm_tm4pc0emhrv1g ret;
};
struct gm_fr_cond_seq_last_semi_dg5dnnc {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_cond_seq_last_semi_from_u5uv59c {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_eat_kw_tvv0v3e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_eat_qmock9g {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_empty_slice_3v2gjd4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5vg2n4m {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_65q32rn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_7t4k5u0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8ckfo47 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_atlcs4j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lmbdkhb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ojer7i1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_expr_dhdi86k {
    gm_frame h;
    gm_t5si4verbkncp ret;
};
struct gm_fr_expected_5famfb9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_nkql463 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fail_e5kqpus {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_3rhg9rp {
    gm_frame h;
    gm_tchftectkig9o l0; /* pat */
    gm_tdr614s65srq8 ret;
};
struct gm_fr_fn_ea33ol4 {
    gm_frame h;
    gm_tchftectkig9o l0; /* pat */
    gm_tdr614s65srq8 ret;
};
struct gm_fr_fn_p541mtq {
    gm_frame h;
    gm_tchftectkig9o l0; /* pat */
    gm_tdr614s65srq8 ret;
};
struct gm_fr_fn_pehop12 {
    gm_frame h;
    gm_taotsjen1vpbb l0; /* a */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_format_681ria4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l794u8n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_qt96oof {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_kind_k239kpg {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_leave_rb20u32 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_58nr42v {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_d51qs68 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fvvkq82 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_jfj8aoh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_mho6jfm {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_taqq58r {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_v5d1o9b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lo_fp82gt4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_missing_semi_ovd1mee {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_b0_1 ret;
};
struct gm_fr_mk_expr_53qj7nd {
    gm_frame h;
    gm_tgred596vnmpr l1; /* k */
    gm_t5si4verbkncp ret;
};
struct gm_fr_names_place_orfurq9 {
    gm_frame h;
    gm_tadebv0hfcfqk l5; /* a */
    uint8_t ret;
};
struct gm_fr_next_id_a7upaf4 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_nth_c0r2nvs {
    gm_frame h;
    gm_t3fcbuehh3bs2 ret;
};
struct gm_fr_nth_is_3fgqmcb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_nth_is_kw_4i9ruj5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_parse_arm_h86all4 {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l2; /* pats */
    gm_tchftectkig9o l4; /* alt */
    gm_t5si4verbkncp l6; /* body */
    gm_tad5e93bv0e6n ret;
};
struct gm_fr_parse_arms_24fl9da {
    gm_frame h;
    void * l0; /* p */
    gm_trqfvmjtt4sij l1; /* arms */
    gm_b16_8 ret;
};
struct gm_fr_parse_binding_ojaae7v {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* names */
    gm_ta8qa3lgiolvh ret;
};
struct gm_fr_parse_block_body_1juv37t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_parse_block_tpg3f1i {
    gm_frame h;
    gm_toc4mrkn2e7o9 ret;
};
struct gm_fr_parse_body_ceee9qv {
    gm_frame h;
    gm_t3u9fpb8pe342 l1; /* s */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_branch_cq0ln75 {
    gm_frame h;
    gm_toc4mrkn2e7o9 ret;
};
struct gm_fr_parse_cond_6sk4htm {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_tdbtfpmsagqs6 l5; /* part */
    gm_t4jn8fl3lmk5k ret;
};
struct gm_fr_parse_cond_part_5vg3hu1 {
    gm_frame h;
    void * l0; /* p */
    gm_tvsta7bc9agmp l1; /* bind */
    gm_tchftectkig9o l2; /* pat */
    gm_t4gut2c9fj1kt l4; /* d */
    gm_t5uop15rhathn ret;
};
struct gm_fr_parse_cond_parts_ohqkl5k {
    gm_frame h;
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_parse_cond_seq_p18qrb0 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_tb74r8q5tp5pa ret;
};
struct gm_fr_parse_elem_0jqgk59 {
    gm_frame h;
    gm_tafvjh6cpln4f l2; /* k */
    gm_toubi40nq8q34 ret;
};
struct gm_fr_parse_elem_kind_fblajg1 {
    gm_frame h;
    gm_t3u9fpb8pe342 l3; /* body */
    gm_tafvjh6cpln4f l5; /* k */
    gm_t5si4verbkncp l6; /* lhs */
    gm_trqfvmjtt4sij l9; /* places */
    gm_t73fjcitlc1g0 l13; /* e */
    gm_t2r7ck70p94ua ret;
};
struct gm_fr_parse_for_q8vk3da {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_trqfvmjtt4sij l4; /* pats */
    gm_t79rbdv4rafe5 l6; /* body */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_if_shktfou {
    gm_frame h;
    gm_tttd8uv612cnc l2; /* c */
    gm_trqfvmjtt4sij l3; /* branches */
    gm_t9t5bnrf784qu l4; /* else_ */
    gm_t5si4verbkncp l8; /* e */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_installs_opt_id008ej {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* terms */
    gm_thk954m1ol1ig ret;
};
struct gm_fr_parse_labeled_block_s1cpmi0 {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_toc4mrkn2e7o9 ret;
};
struct gm_fr_parse_let_else_e2n01r7 {
    gm_frame h;
    gm_tchftectkig9o l1; /* pat */
    gm_t5si4verbkncp l2; /* value */
    gm_t5si4verbkncp l3; /* fallback */
    gm_t2r7ck70p94ua ret;
};
struct gm_fr_parse_match_1lcgsrh {
    gm_frame h;
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_pattern_binding_llafqnj {
    gm_frame h;
    void * l0; /* p */
    gm_tchftectkig9o l1; /* pat */
    gm_t5si4verbkncp l3; /* value */
    gm_t5si4verbkncp l7; /* value */
    gm_t4gut2c9fj1kt l8; /* d */
    gm_tv2uf4leil5hq l11; /* b */
    gm_tsb0jkvp3a17g ret;
};
struct gm_fr_parse_rhs_9susfpi {
    gm_frame h;
    gm_t5si4verbkncp l2; /* first */
    gm_trqfvmjtt4sij l3; /* elems */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_seq_expr_6up60aa {
    gm_frame h;
    gm_t3u9fpb8pe342 l3; /* first */
    gm_trqfvmjtt4sij l4; /* stmts */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_parse_seq_until_4te5n7g {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_t3u9fpb8pe342 l7; /* s */
    gm_b16_8 ret;
};
struct gm_fr_parse_top_destructuring_d6r08d8 {
    gm_frame h;
    gm_th4q2t8eg7knd l2; /* k */
    gm_tv2uf4leil5hq l3; /* b */
    gm_ta8qa3lgiolvh ret;
};
struct gm_fr_parse_when_stmt_a9ra0gh {
    gm_frame h;
    gm_t79rbdv4rafe5 l3; /* then */
    gm_ttrm2ubqha4nn l4; /* else_ */
    gm_t5q7g12jsm3oo ret;
};
struct gm_fr_parse_while_gvp1mcm {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_tttd8uv612cnc l4; /* c */
    gm_t79rbdv4rafe5 l5; /* body */
    gm_t5si4verbkncp l7; /* brk */
    gm_trqfvmjtt4sij l8; /* branches */
    gm_t5si4verbkncp l9; /* test */
    gm_t79rbdv4rafe5 l10; /* loop_body */
    gm_t5si4verbkncp l11; /* always */
    gm_trqfvmjtt4sij l12; /* parts */
    gm_t2r7ck70p94ua ret;
};
struct gm_fr_parse_with_hlmj8pt {
    gm_frame h;
    gm_t1s75i08qtptd l1; /* label */
    gm_trqfvmjtt4sij l4; /* handlers */
    gm_trqfvmjtt4sij l5; /* installs */
    gm_t79rbdv4rafe5 l7; /* body */
    gm_t5asan7c3lidi ret;
};
struct gm_fr_pattern_binds_ahead_o32bumc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_plain_names_j487325 {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* names */
    gm_tadebv0hfcfqk l5; /* a */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_pop_vr08sii {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_push_0ie7e7i {
    gm_frame h;
    gm_tcuumjkg5eni6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k {
    gm_frame h;
    gm_tndsf0a4f4lj0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud {
    gm_frame h;
    gm_t3u9fpb8pe342 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp {
    gm_frame h;
    gm_t5si4verbkncp l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_eb7kbhp {
    gm_frame h;
    gm_tdbtfpmsagqs6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_l8mrumu {
    gm_frame h;
    gm_t73fjcitlc1g0 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_nnonkr8 {
    gm_frame h;
    gm_tchftectkig9o l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s5rtia7 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_sp4rdql {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_47d6kh3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_4bta8ne {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h9tbucc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_igbb8pf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j84rt9h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ljd0ph4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_svv4jpn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reject_assign_after_cond_utj4j69 {
    gm_frame h;
    gm_t4gut2c9fj1kt l3; /* d */
    gm_t9qkh0rsooc8d ret;
};
struct gm_fr_report_diag_big1nsf {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_report_djvi2hf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_set_restr_p85qqmv {
    gm_frame h;
    gm_toh0ootodhjue ret;
};
struct gm_fr_shrink_to_lo_iok07dh {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_bm4ll8d {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_span_from_1sqap0o {
    gm_frame h;
    gm_tl874t2atnlh3 ret;
};
struct gm_fr_starts_block_like_8e0988t {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stmt_expr_vt80l79 {
    gm_frame h;
    gm_t3u9fpb8pe342 l1; /* s */
    gm_t79rbdv4rafe5 l3; /* b */
    gm_trqfvmjtt4sij l4; /* stmts */
    gm_t5si4verbkncp ret;
};
struct gm_fr_stray_operator_gmqs969 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_tok_ai6sc12 {
    gm_frame h;
    void * ret;
};
struct gm_fr_wrap_prefix_1ubklhi {
    gm_frame h;
    gm_t5si4verbkncp l2; /* e */
    gm_trqfvmjtt4sij l3; /* stmts */
    gm_t5si4verbkncp ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq2ceic3f8rp(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b);
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b);
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b);
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b);
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint8_t gm_f_after_brace_899jftv(void * a0);
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb(const void * a0);
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb_c(gm_t3fcbuehh3bs2 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_at_eof_ebcpkv0(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) uint8_t gm_f_at_reported_kw_name_it872te(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_attributed_binding_ahead_k9noef4(void * a0);
__attribute__((aligned(4))) uint8_t gm_f_binding_ahead_cjedtav(void * a0);
__attribute__((aligned(4))) void gm_f_block_of_svjcjuv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_block_of_svjcjuv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_dg5dnnc(void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_from_u5uv59c(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_continues_only_ukt38u7(const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_rhl0asi_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5vg2n4m(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7t4k5u0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojer7i1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_member_14ofua7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, uint8_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_enter_5bf793b(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_enter_5bf793b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_error_expr_dhdi86k(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_ijgfrs1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_kw_7kbmp0i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t0u0j6voh3loe gm_f_expect_kw_7kbmp0i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_fail_diag_u0q4kp3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_fn_3rhg9rp(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_fn_ea33ol4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_fn_p541mtq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_pehop12(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l794u8n(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l794u8n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qt96oof(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qt96oof_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void * gm_f_generic_type_function_r93le2n(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_generic_type_function_r93le2n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_d51qs68(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_d51qs68_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_taqq58r(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_taqq58r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_members_oq7gs8i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_closure a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_missing_semi_ovd1mee(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_missing_semi_ovd1mee_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2);
__attribute__((aligned(4))) uint8_t gm_f_names_place_orfurq9(void * a0);
__attribute__((aligned(4))) void * gm_f_new_0oj2e9g(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_0oj2e9g_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_5bcttcf(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_5bcttcf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_7hdc0s2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_7hdc0s2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lrokjci(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lrokjci_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_qlsqbft(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_qlsqbft_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ulodmu9(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ulodmu9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0);
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_kw_4i9ruj5(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) uint8_t gm_f_nth_is_name_oqhoobd(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_arm_h86all4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_attrs_imvfdlq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_binding_ojaae7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_binding_ojaae7v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_body_ceee9qv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_body_ceee9qv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_branch_cq0ln75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_branch_cq0ln75_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_6sk4htm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_6sk4htm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_part_5vg3hu1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_part_5vg3hu1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_parse_cond_parts_ohqkl5k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_parse_cond_parts_ohqkl5k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_parse_cond_seq_p18qrb0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_cond_seq_p18qrb0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_elem_0jqgk59(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_elem_0jqgk59_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_elem_kind_fblajg1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_elem_kind_fblajg1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_expr_bkb2n6e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_for_q8vk3da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_for_q8vk3da_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_head_expr_6sofdhn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_head_expr_6sofdhn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_ident_n2c6b75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_ident_n2c6b75_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_if_shktfou(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_if_shktfou_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_installs_opt_id008ej(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_installs_opt_id008ej_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_labeled_block_s1cpmi0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_labeled_block_s1cpmi0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_let_else_e2n01r7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_parse_let_else_e2n01r7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2);
__attribute__((aligned(4))) void gm_f_parse_match_1lcgsrh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_match_1lcgsrh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_name_figjvbe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_parse_pattern_binding_llafqnj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_pattern_binding_llafqnj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_pattern_mggn9o4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_pattern_mggn9o4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_primary_1vvr4ji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_primary_1vvr4ji_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_rhs_9susfpi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_rhs_9susfpi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_seq_until_4te5n7g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_seq_until_4te5n7g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1);
__attribute__((aligned(4))) void gm_f_parse_top_destructuring_d6r08d8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_top_destructuring_d6r08d8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_2m93dtq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_type_in_bvi7uav_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_toh0ootodhjue a1);
__attribute__((aligned(4))) void gm_f_parse_when_stmt_a9ra0gh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_when_stmt_a9ra0gh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_while_gvp1mcm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_while_gvp1mcm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_pattern_binds_ahead_o32bumc(void * a0);
__attribute__((aligned(4))) void gm_f_plain_names_j487325(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_plain_names_j487325_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_vr08sii(void *gm_out, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_punct_text_ov4r40u(gm_t9qkh0rsooc8d a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4rdql(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4rdql_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_recover_from_mjv4u61(void * a0, uint64_t a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_svv4jpn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_svv4jpn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_reject_assign_after_cond_utj4j69(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_reject_assign_after_cond_utj4j69_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_lo_iok07dh(gm_cseahvg8v7p0vs a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_speculate_j6q99ri(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_speculate_j6q99ri_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_starts_block_like_8e0988t(void * a0);
__attribute__((aligned(4))) void gm_f_stmt_expr_vt80l79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_stmt_expr_vt80l79_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stray_operator_gmqs969(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stray_operator_gmqs969_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0);
__attribute__((aligned(4))) void gm_f_wrap_prefix_1ubklhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_wrap_prefix_1ubklhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
extern const gm_cspi4h2fe0a_t gm_cspi4h2fe0a[1] __attribute__((aligned(8)));
extern const gm_k5e1r4pi5oj_t gm_k5e1r4pi5oj[1] __attribute__((aligned(8)));
extern const gm_kcste4ph7lc_t gm_kcste4ph7lc[1] __attribute__((aligned(8)));
extern const gm_kepdq5hb5it_t gm_kepdq5hb5it[1] __attribute__((aligned(8)));
extern const gm_kh5ac5o2472_t gm_kh5ac5o2472[1] __attribute__((aligned(8)));
extern const gm_kivb8gh6mgo_t gm_kivb8gh6mgo[1] __attribute__((aligned(8)));
extern const gm_kjnscs7ovli_t gm_kjnscs7ovli[1] __attribute__((aligned(8)));
extern const gm_kqg9ikmft3b_t gm_kqg9ikmft3b[1] __attribute__((aligned(8)));
extern const gm_kqhkg2473ub_t gm_kqhkg2473ub[1] __attribute__((aligned(8)));
extern const gm_ksu360ln67n_t gm_ksu360ln67n[1] __attribute__((aligned(8)));
extern const uint8_t gm_s007q61b9uph0[33];
extern const uint8_t gm_s0egga7ba3f9g[61];
extern const uint8_t gm_s12o1r7qdgr7d[32];
extern const uint8_t gm_s1pvh8pfrs3ir[7];
extern const uint8_t gm_s2fp7iapio2lo[11];
extern const uint8_t gm_s3abnrqgcebg2[71];
extern const uint8_t gm_s4kh79b1n92pm[10];
extern const uint8_t gm_s5dpb04jti9nb[17];
extern const uint8_t gm_s66f1c3vfs9g1[87];
extern const uint8_t gm_s6potndd81isk[84];
extern const uint8_t gm_s81l5nfn343vd[49];
extern const uint8_t gm_s8m5q4i8uoe5j[6];
extern const uint8_t gm_sat5jmu7f8npq[30];
extern const uint8_t gm_sb4luagqqd8ft[68];
extern const uint8_t gm_sch7oi3mtumqk[122];
extern const uint8_t gm_sci97eob80e74[11];
extern const uint8_t gm_scnb11g2ghrd0[35];
extern const uint8_t gm_scr7nb74j7vhg[41];
extern const uint8_t gm_sd48v0fh5kl37[24];
extern const uint8_t gm_sdl8mgtvebfcs[3];
extern const uint8_t gm_sesv28ieetg4r[32];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sg0v3k1drvvpq[48];
extern const uint8_t gm_sgpdmvc9s0d2p[3];
extern const uint8_t gm_sh0j2ggs1vvoa[2];
extern const uint8_t gm_sitbu884cbr46[96];
extern const uint8_t gm_sj486prdcn2go[14];
extern const uint8_t gm_sk2sae8qmnmbb[31];
extern const uint8_t gm_skprsag8qovlp[22];
extern const uint8_t gm_sl4ar79uq2fob[99];
extern const uint8_t gm_smglbbtmdmip2[6];
extern const uint8_t gm_snemlnnsbdb13[46];
extern const uint8_t gm_so7em1q8clnib[8];
extern const uint8_t gm_solmvcv01i5lk[23];
extern const uint8_t gm_sp796mgrgp4mj[45];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const uint8_t gm_sq5grn4267090[63];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcp33bek143l58[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_ssce05hnjd595[32];
extern const uint8_t gm_ssp6molhm7a6p[38];
extern const uint8_t gm_st92e02eptd2q[50];
extern const uint8_t gm_su5aphvk91ma7[44];
extern const uint8_t gm_svjpbs3o1on3v[183];
extern const gm_tmpl gm_tpl30bsqpfobjg8;
extern const gm_tmpl gm_tplee1qkrn1cq16;
extern const gm_tmpl gm_tpljtd2ora02kne;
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
inline bool gm_eqbdg26q4aml(const uint8_t *a, const uint8_t *b) {
    if (!gm_eqbihgc69jv3(a + 0, b + 0)) return false;
    if (!gm_eqk7n1cdvnss(a + 16, b + 16)) return false;
    return true;
}
inline bool gm_eqbihgc69jv3(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eqk7n1cdvnss(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqpa2btif7eh(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqrv7v3j3o54(const uint8_t *a, const uint8_t *b) {
    return GM_LD(void *, a) == GM_LD(void *, b);
}
inline bool gm_eqt7ftn1841u(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)2) return gm_eq2ceic3f8rp(a + 8, b + 8);
    if (ta == (uint8_t)3) return gm_eqrv7v3j3o54(a + 8, b + 8);
    if (ta == (uint8_t)4) return gm_eqpa2btif7eh(a + 8, b + 8);
    if (ta == (uint8_t)5) return gm_eqbdg26q4aml(a + 8, b + 8);
    if (ta == (uint8_t)6) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)7) return gm_eq0iqiubfm7e(a + 8, b + 8);
    if (ta == (uint8_t)8) return gm_eqv3tj1pu43g(a + 8, b + 8);
    return true;
}
inline bool gm_eqv3tj1pu43g(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_54906rm(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_54906rm F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)8ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_eof_ebcpkv0(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_eof_ebcpkv0 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)((t4 == ((uint8_t)9ULL)));
    gm_t3fcbuehh3bs2 t6;
    GM_ST(uint8_t, (uint8_t *)&t6 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t6 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t6 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 8, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t6 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)9ULL));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_kw_p0r3sr9(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_kw_p0r3sr9 F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t3fcbuehh3bs2 t3;
    gm_f_kind_k239kpg((void *)&t3, t2);
    gm_t9qkh0rsooc8d t4 = gm_l1;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t6 = (uint8_t)(t5 == ((uint8_t)2ULL));
    if (t6) {
        gm_t9qkh0rsooc8d t7 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t3) + 8));
        t6 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t7), ((uint8_t *)&t4));
    }
    uint8_t t8 = (uint8_t)(t6);
    gm_t3fcbuehh3bs2 t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t9 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t9 + 8), t4);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_at_word_18dnh5f(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_word_18dnh5f F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* word */
    gm_b16_8 gm_l2; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 135u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    gm_t3fcbuehh3bs2 gm_l4;
    void * t5 = gm_l0;
    gm_f_nth_c0r2nvs((void *)&gm_l4, t5, ((uint64_t)0ULL));
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            gm_b16_8 t9 = gm_l2;
            gm_b16_8 t10 = gm_l1;
            uint8_t t11 = (gm_eq0iqiubfm7e(((uint8_t *)&t9), ((uint8_t *)&t10)));
            gm_l3 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcuiab49hlgv7g, 173, 58);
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
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5e1r4pi5oj)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_box_j4urmed_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_box_j4urmed F;
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    void * t2 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l0)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k5e1r4pi5oj)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t2;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_bump_q2i40re(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bump_q2i40re F;
    void * gm_l0; /* p */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_f_tok_ai6sc12(t2);
        memmove(((uint8_t *)&F.l1), ((uint8_t *)t3), 48);
    }
    {
        gm_t3fcbuehh3bs2 t4 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l1));
        uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
        uint8_t t6 = (uint8_t)(!(t5 == ((uint8_t)9ULL)));
        gm_t3fcbuehh3bs2 t7;
        GM_ST(uint8_t, (uint8_t *)&t7 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t7 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t7 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t7 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)9ULL));
        if (t6) {
            void * t8 = gm_l0;
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 72));
            uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
            if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 141, 9);
            uint64_t t13 = r11;
            GM_ST(uint64_t, (((uint8_t *)t8) + 72), t13);
            void * t14 = gm_l0;
            uint32_t t15 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 32) + 8));
            GM_ST(uint32_t, (((uint8_t *)t14) + 80), t15);
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_dg5dnnc(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cond_seq_last_semi_dg5dnnc F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 72));
    gm_tf5srh4mp4b3i t5 = gm_f_cond_seq_last_semi_from_u5uv59c(t2, t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_eat_kw_tvv0v3e(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_kw_tvv0v3e F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_kw_p0r3sr9(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_eat_qmock9g(void * a0, gm_t9qkh0rsooc8d a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eat_qmock9g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = gm_l1;
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    uint8_t t5 = (uint8_t)!t4;
    if (t5) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t6 = gm_l0;
    gm_tm4pc0emhrv1g t7;
    gm_f_bump_q2i40re((void *)&t7, t6);
    F.ret = ((uint8_t)1);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3v2gjd4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5vg2n4m(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_5vg2n4m F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_65q32rn(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_65q32rn F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_7t4k5u0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_7t4k5u0 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8ckfo47(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8ckfo47 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_atlcs4j(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_atlcs4j F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lmbdkhb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lmbdkhb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojer7i1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ojer7i1 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 72)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 144)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_error_expr_dhdi86k(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_error_expr_dhdi86k F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_tgred596vnmpr t4;
    memset(&t4, 0, sizeof t4);
    GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)49ULL));
    gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t2, &t4, GM_CONV(gm_cseahvg8v7p0vs, t3));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t2, t4, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_expected_5famfb9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_expected_5famfb9 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* what */
    GM_STACK_CHECK(&F, 188u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
        gm_b16_8 t5 = gm_l1;
        void * t6 = gm_l0;
        gm_t3fcbuehh3bs2 t7;
        gm_f_kind_k239kpg((void *)&t7, t6);
        gm_b16_8 t8 = gm_f_describe_rhl0asi_sso7d0d((void *)NULL, cx, NULL, &t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        gm_b16_8 t10 = gm_f_format_681ria4_sso7d0d((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        gm_b0_1 t12 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t2, t4, t11);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463 F;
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
        gm_b0_1 t16 = gm_f_regrow_h08har5((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 144)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 144);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463 F;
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
        gm_b0_1 t16 = gm_f_regrow_h08har5_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 144)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 144);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fail_e5kqpus_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_fail_e5kqpus F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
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
    gm_b0_1 t6 = gm_f_fail_diag_u0q4kp3_sso7d0d((void *)NULL, cx, NULL, t2, &t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_681ria4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_681ria4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_skprsag8qovlp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljtd2ora02kne), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l794u8n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l794u8n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s81l5nfn343vd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplee1qkrn1cq16), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l794u8n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l794u8n F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s81l5nfn343vd));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplee1qkrn1cq16), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qt96oof(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qt96oof F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6potndd81isk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(83));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl30bsqpfobjg8), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_qt96oof_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_qt96oof F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6potndd81isk));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(83));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl30bsqpfobjg8), t3);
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
inline __attribute__((aligned(4))) void gm_f_kind_k239kpg(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_k239kpg F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    memmove(gm_out, ((uint8_t *)t3), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_leave_rb20u32(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_leave_rb20u32 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 132));
    uint32_t x7 = t4;
    uint32_t r5 = (uint32_t)(x7 - ((uint32_t)1ULL)); bool o6 = r5 > x7;
    if (o6) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 366, 5);
    uint32_t t8 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 132), t8);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_list_58nr42v(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4();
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4();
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
inline __attribute__((aligned(4))) void gm_f_list_d51qs68(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_d51qs68 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5vg2n4m();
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
inline __attribute__((aligned(4))) void gm_f_list_d51qs68_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_d51qs68 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_5vg2n4m();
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
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fvvkq82 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8ckfo47();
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
inline __attribute__((aligned(4))) void gm_f_list_fvvkq82_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fvvkq82 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8ckfo47();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj();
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
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jfj8aoh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7t4k5u0();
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
inline __attribute__((aligned(4))) void gm_f_list_jfj8aoh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_jfj8aoh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_7t4k5u0();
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
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mho6jfm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_65q32rn();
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
inline __attribute__((aligned(4))) void gm_f_list_mho6jfm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_mho6jfm F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_65q32rn();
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
inline __attribute__((aligned(4))) void gm_f_list_taqq58r(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_taqq58r F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ojer7i1();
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
inline __attribute__((aligned(4))) void gm_f_list_taqq58r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_taqq58r F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ojer7i1();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb();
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
inline __attribute__((aligned(4))) void gm_f_list_v5d1o9b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_v5d1o9b F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lmbdkhb();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb();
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
inline __attribute__((aligned(4))) uint32_t gm_f_lo_fp82gt4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lo_fp82gt4 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 gm_l1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l1 = t3;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_mk_expr_53qj7nd(void *gm_out, void * a0, const void * a1, gm_cseahvg8v7p0vs a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mk_expr_53qj7nd F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = GM_CONV(gm_tl874t2atnlh3, a2);
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_next_id_a7upaf4(t2);
    gm_tl874t2atnlh3 t4 = gm_l2;
    gm_tgred596vnmpr t5 = GM_LD(gm_tgred596vnmpr, ((uint8_t *)&F.l1));
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), t3);
    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t5);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_next_id_a7upaf4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_id_a7upaf4 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* id */
    void * gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 56));
    uint32_t t4 = GM_LD(uint32_t, ((uint8_t *)t3));
    gm_l1 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 56));
    void * t7 = (void *)((uint8_t *)t6);
    gm_l2 = t7;
    void * t8 = gm_l2;
    void * t9 = gm_l2;
    uint32_t t10 = GM_LD(uint32_t, ((uint8_t *)t9));
    uint32_t r11; bool o12 = __builtin_add_overflow(t10, ((uint32_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 375, 5);
    uint32_t t13 = r11;
    GM_ST(uint32_t, ((uint8_t *)t8), t13);
    uint32_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_nth_c0r2nvs(void *gm_out, void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_c0r2nvs F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    uint64_t t7 = gm_l1;
    uint64_t r8; bool o9 = __builtin_add_overflow(t6, t7, &r8);
    if (o9) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 130, 70);
    uint64_t t10 = r8;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t11) + 8) + 8));
    uint64_t x15 = t12;
    uint64_t r13 = (uint64_t)(x15 - ((uint64_t)1ULL)); bool o14 = r13 > x15;
    if (o14) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 130, 85);
    uint64_t t16 = r13;
    uint64_t t17 = (t10 < t16 ? t10 : t16);
    if ((uintptr_t)t17 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t17, t4, gm_srcuiab49hlgv7g, 130, 62);
    memmove(gm_out, (((uint8_t *)t3) + (uintptr_t)t17 * 48), 32);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_3fgqmcb(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_3fgqmcb F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t3fcbuehh3bs2 t4;
    gm_f_nth_c0r2nvs((void *)&t4, t2, t3);
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)8ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t8), ((uint8_t *)&t5));
    }
    uint8_t t9 = (uint8_t)(t7);
    gm_t3fcbuehh3bs2 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)8ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t5);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_nth_is_kw_4i9ruj5(void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nth_is_kw_4i9ruj5 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* n */
    gm_t9qkh0rsooc8d gm_l2; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_t3fcbuehh3bs2 t4;
    gm_f_nth_c0r2nvs((void *)&t4, t2, t3);
    gm_t9qkh0rsooc8d t5 = gm_l2;
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&t4) + 0));
    uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
    if (t7) {
        gm_t9qkh0rsooc8d t8 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t4) + 8));
        t7 = (uint8_t)gm_eq2ceic3f8rp(((uint8_t *)&t8), ((uint8_t *)&t5));
    }
    uint8_t t9 = (uint8_t)(t7);
    gm_t3fcbuehh3bs2 t10;
    GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
    GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
    GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)2ULL));
    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t5);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arms_24fl9da F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_58nr42v((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s8m5q4i8uoe5j));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_pehop12, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arms_24fl9da F;
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_trqfvmjtt4sij t2;
    gm_f_list_58nr42v_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l1 = t2;
    void * t3 = F.l0;
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s8m5q4i8uoe5j));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_closure t5 = ((gm_closure){(void *)gm_f_fn_pehop12, (void *)&F.h, cx});
    gm_b0_1 t6 = gm_f_members_oq7gs8i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_block_body_1juv37t F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* elems */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)67ULL));
    gm_b16_8 t4 = gm_f_parse_seq_until_4te5n7g((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t4;
    void * t5 = gm_l0;
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)67ULL));
    uint8_t t7 = gm_f_eat_qmock9g(t5, t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        void * t9 = gm_l0;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_solmvcv01i5lk));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(22));
        gm_b0_1 t11 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t12 = gm_l1;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_block_body_1juv37t F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* elems */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)67ULL));
    gm_b16_8 t4 = gm_f_parse_seq_until_4te5n7g_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t4;
    void * t5 = gm_l0;
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)67ULL));
    uint8_t t7 = gm_f_eat_qmock9g(t5, t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        void * t9 = gm_l0;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_solmvcv01i5lk));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(22));
        gm_b0_1 t11 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t12 = gm_l1;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0ie7e7i F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ojer7i1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_igbb8pf((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0ie7e7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0ie7e7i F;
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
        gm_b16_8 t9 = gm_f_empty_slice_ojer7i1();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_igbb8pf_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 72), ((uint8_t *)a1), 72);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 72)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k F;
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)&F.l1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud F;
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)&F.l1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 96), ((uint8_t *)&F.l1), 96);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)&F.l1), 80);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_eb7kbhp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_eb7kbhp F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lmbdkhb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_4bta8ne_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 80), ((uint8_t *)&F.l1), 80);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l8mrumu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8ckfo47();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_47d6kh3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)a1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l8mrumu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l8mrumu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8ckfo47();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_47d6kh3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 144), ((uint8_t *)a1), 144);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 144)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nnonkr8 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7t4k5u0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j84rt9h((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_nnonkr8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_nnonkr8 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_7t4k5u0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j84rt9h_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5rtia7 F;
    void * gm_l0; /* l */
    gm_t08olq97rscn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_65q32rn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ljd0ph4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s5rtia7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_s5rtia7 F;
    void * gm_l0; /* l */
    gm_t08olq97rscn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_65q32rn();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ljd0ph4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4rdql(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_sp4rdql F;
    void * gm_l0; /* l */
    gm_th2lqbo77pvsc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_5vg2n4m();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_svv4jpn((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_sp4rdql_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_sp4rdql F;
    void * gm_l0; /* l */
    gm_th2lqbo77pvsc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_5vg2n4m();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_svv4jpn_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)&gm_l1), 24);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 24)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_47d6kh3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_47d6kh3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_47d6kh3 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_4bta8ne_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_4bta8ne F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)80ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)144ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_igbb8pf F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_igbb8pf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_igbb8pf F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)72ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j84rt9h F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j84rt9h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j84rt9h F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ljd0ph4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ljd0ph4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ljd0ph4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_svv4jpn(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_svv4jpn F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_svv4jpn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_svv4jpn F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)24ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_diag_big1nsf F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 258, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_b0_1 t10 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t9, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_diag_big1nsf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_diag_big1nsf F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 258, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_b0_1 t10 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t9, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 252, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07((void *)NULL, cx, NULL, t9, t10, t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_djvi2hf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_report_djvi2hf F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 136));
    uint64_t r5; bool o6 = __builtin_add_overflow(t4, ((uint64_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcuiab49hlgv7g, 252, 5);
    uint64_t t7 = r5;
    GM_ST(uint64_t, (((uint8_t *)t2) + 136), t7);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 64));
    gm_tl874t2atnlh3 t10 = gm_l1;
    gm_b16_8 t11 = gm_l2;
    gm_b0_1 t12 = gm_f_report_eardf07_sso7d0d((void *)NULL, cx, NULL, t9, t10, t11);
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
inline __attribute__((aligned(4))) gm_cs3cuou245tr5f gm_f_set_restr_p85qqmv(void * a0, gm_cs3cuou245tr5f a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_set_restr_p85qqmv F;
    void * gm_l0; /* p */
    gm_toh0ootodhjue gm_l1; /* r */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK_SHALLOW(&F, 45u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_toh0ootodhjue, a1);
    void * t2 = gm_l0;
    gm_toh0ootodhjue t3 = GM_LD(gm_toh0ootodhjue, (((uint8_t *)t2) + 128));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_toh0ootodhjue t5 = gm_l1;
    GM_ST(gm_toh0ootodhjue, (((uint8_t *)t4) + 128), t5);
    gm_toh0ootodhjue t6 = gm_l2;
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
gm_fprop:
    return GM_CONV(gm_cs3cuou245tr5f, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_shrink_to_lo_iok07dh(gm_cseahvg8v7p0vs a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_shrink_to_lo_iok07dh F;
    gm_tl874t2atnlh3 gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = GM_CONV(gm_tl874t2atnlh3, a0);
    uint32_t t2 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
    gm_tl874t2atnlh3 t5;
    GM_ST(uint32_t, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 4), t3);
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_bm4ll8d(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_bm4ll8d F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_f_tok_ai6sc12(t2);
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t3) + 32));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_from_1sqap0o(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_span_from_1sqap0o F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK_SHALLOW(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 80));
    uint32_t t7 = gm_l1;
    uint32_t t8 = (t6 > t7 ? t6 : t7);
    gm_tl874t2atnlh3 t9;
    GM_ST(uint32_t, ((uint8_t *)&t9 + 0), t3);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 4), t4);
    GM_ST(uint32_t, ((uint8_t *)&t9 + 8), t8);
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
gm_fprop:
    return GM_CONV(gm_cseahvg8v7p0vs, F.ret);
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stray_operator_gmqs969(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_stray_operator_gmqs969 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_svjpbs3o1on3v));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(182));
    gm_b0_1 t6 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t2, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_stray_operator_gmqs969_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_stray_operator_gmqs969 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t3));
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_svjpbs3o1on3v));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(182));
    gm_b0_1 t6 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t2, t4, t5);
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
inline __attribute__((aligned(4))) void * gm_f_tok_ai6sc12(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_tok_ai6sc12 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 72));
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 8) + 8));
    uint64_t x11 = t8;
    uint64_t r9 = (uint64_t)(x11 - ((uint64_t)1ULL)); bool o10 = r9 > x11;
    if (o10) gm_trap("integer overflow in `-`", gm_srcuiab49hlgv7g, 126, 73);
    uint64_t t12 = r9;
    uint64_t t13 = (t6 < t12 ? t6 : t12);
    if ((uintptr_t)t13 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t13, t4, gm_srcuiab49hlgv7g, 126, 56);
    void * t14 = (void *)(((uint8_t *)t3) + (uintptr_t)t13 * 48);
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_assign_op_0s1u8tb F;
    gm_t3fcbuehh3bs2 gm_l0; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 309u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t6k157sild47t gm_l1;
    {
        {
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)8ULL));
            if (!t24) {
                goto gm_lb2;
            }
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)22ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_tjsp7bhdn2e8j t27;
            GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
            GM_ST(uint8_t, (uint8_t *)&t27 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
            gm_t6k157sild47t t28;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t28), t27);
            ((uint8_t *)&t28)[3] = 1;
            gm_l1 = t28;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
            if (!t30) {
                goto gm_lb3;
            }
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)23ULL));
            if (!t32) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t33;
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t34 + 1), t33);
            gm_tjsp7bhdn2e8j t35;
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t35 + 1), t34);
            gm_t6k157sild47t t36;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t36), t35);
            ((uint8_t *)&t36)[3] = 1;
            gm_l1 = t36;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)8ULL));
            if (!t38) {
                goto gm_lb4;
            }
            uint8_t t39 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)24ULL));
            if (!t40) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t41;
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t42;
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t42 + 1), t41);
            gm_tjsp7bhdn2e8j t43;
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t43 + 1), t42);
            gm_t6k157sild47t t44;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t44), t43);
            ((uint8_t *)&t44)[3] = 1;
            gm_l1 = t44;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)8ULL));
            if (!t46) {
                goto gm_lb5;
            }
            uint8_t t47 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t48 = (uint8_t)(t47 == ((uint8_t)25ULL));
            if (!t48) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t49;
            GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t50;
            GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t50 + 1), t49);
            gm_tjsp7bhdn2e8j t51;
            GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t51 + 1), t50);
            gm_t6k157sild47t t52;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t52), t51);
            ((uint8_t *)&t52)[3] = 1;
            gm_l1 = t52;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)8ULL));
            if (!t54) {
                goto gm_lb6;
            }
            uint8_t t55 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t56 = (uint8_t)(t55 == ((uint8_t)26ULL));
            if (!t56) {
                goto gm_lb6;
            }
            gm_ts6oqppjh0ba3 t57;
            GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)4ULL));
            gm_tjsp7bhdn2e8j t58;
            GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t58 + 1), t57);
            gm_t6k157sild47t t59;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t59), t58);
            ((uint8_t *)&t59)[3] = 1;
            gm_l1 = t59;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t61 = (uint8_t)(t60 == ((uint8_t)8ULL));
            if (!t61) {
                goto gm_lb7;
            }
            uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)27ULL));
            if (!t63) {
                goto gm_lb7;
            }
            gm_ts6oqppjh0ba3 t64;
            GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)5ULL));
            gm_tjsp7bhdn2e8j t65;
            GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t65 + 1), t64);
            gm_t6k157sild47t t66;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t66), t65);
            ((uint8_t *)&t66)[3] = 1;
            gm_l1 = t66;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)8ULL));
            if (!t68) {
                goto gm_lb8;
            }
            uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)28ULL));
            if (!t70) {
                goto gm_lb8;
            }
            gm_t9qkh0rsooc8d t71;
            GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)0ULL));
            gm_ts6oqppjh0ba3 t72;
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t72 + 1), t71);
            gm_tjsp7bhdn2e8j t73;
            GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t73 + 1), t72);
            gm_t6k157sild47t t74;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t74), t73);
            ((uint8_t *)&t74)[3] = 1;
            gm_l1 = t74;
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t76 = (uint8_t)(t75 == ((uint8_t)8ULL));
            if (!t76) {
                goto gm_lb9;
            }
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)29ULL));
            if (!t78) {
                goto gm_lb9;
            }
            gm_ts6oqppjh0ba3 t79;
            GM_ST(uint8_t, (uint8_t *)&t79 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)6ULL));
            gm_tjsp7bhdn2e8j t80;
            GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t80 + 1), t79);
            gm_t6k157sild47t t81;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t81), t80);
            ((uint8_t *)&t81)[3] = 1;
            gm_l1 = t81;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t83 = (uint8_t)(t82 == ((uint8_t)8ULL));
            if (!t83) {
                goto gm_lb10;
            }
            uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)30ULL));
            if (!t85) {
                goto gm_lb10;
            }
            gm_ts6oqppjh0ba3 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)7ULL));
            gm_tjsp7bhdn2e8j t87;
            GM_ST(uint8_t, ((uint8_t *)&t87 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t87 + 1), t86);
            gm_t6k157sild47t t88;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t88), t87);
            ((uint8_t *)&t88)[3] = 1;
            gm_l1 = t88;
            goto gm_lb1;
        }
gm_lb10:;
        {
            uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)8ULL));
            if (!t90) {
                goto gm_lb11;
            }
            uint8_t t91 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)31ULL));
            if (!t92) {
                goto gm_lb11;
            }
            gm_ts6oqppjh0ba3 t93;
            GM_ST(uint8_t, (uint8_t *)&t93 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)8ULL));
            gm_tjsp7bhdn2e8j t94;
            GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t94 + 1), t93);
            gm_t6k157sild47t t95;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t95), t94);
            ((uint8_t *)&t95)[3] = 1;
            gm_l1 = t95;
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)8ULL));
            if (!t97) {
                goto gm_lb12;
            }
            uint8_t t98 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t99 = (uint8_t)(t98 == ((uint8_t)32ULL));
            if (!t99) {
                goto gm_lb12;
            }
            gm_ts6oqppjh0ba3 t100;
            GM_ST(uint8_t, (uint8_t *)&t100 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t100 + 0), ((uint8_t)9ULL));
            gm_tjsp7bhdn2e8j t101;
            GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t101 + 1), t100);
            gm_t6k157sild47t t102;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t102), t101);
            ((uint8_t *)&t102)[3] = 1;
            gm_l1 = t102;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)8ULL));
            if (!t104) {
                goto gm_lb13;
            }
            uint8_t t105 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)33ULL));
            if (!t106) {
                goto gm_lb13;
            }
            gm_t9qkh0rsooc8d t107;
            GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t108;
            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t108 + 1), t107);
            gm_tjsp7bhdn2e8j t109;
            GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t109 + 1), t108);
            gm_t6k157sild47t t110;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t110), t109);
            ((uint8_t *)&t110)[3] = 1;
            gm_l1 = t110;
            goto gm_lb1;
        }
gm_lb13:;
        {
            uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)8ULL));
            if (!t112) {
                goto gm_lb14;
            }
            uint8_t t113 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)34ULL));
            if (!t114) {
                goto gm_lb14;
            }
            gm_t9qkh0rsooc8d t115;
            GM_ST(uint8_t, ((uint8_t *)&t115 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t116;
            GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t116 + 1), t115);
            gm_tjsp7bhdn2e8j t117;
            GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t117 + 1), t116);
            gm_t6k157sild47t t118;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t118), t117);
            ((uint8_t *)&t118)[3] = 1;
            gm_l1 = t118;
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t120 = (uint8_t)(t119 == ((uint8_t)8ULL));
            if (!t120) {
                goto gm_lb15;
            }
            uint8_t t121 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t122 = (uint8_t)(t121 == ((uint8_t)35ULL));
            if (!t122) {
                goto gm_lb15;
            }
            gm_t9qkh0rsooc8d t123;
            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t124;
            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t124 + 1), t123);
            gm_tjsp7bhdn2e8j t125;
            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t125 + 1), t124);
            gm_t6k157sild47t t126;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t126), t125);
            ((uint8_t *)&t126)[3] = 1;
            gm_l1 = t126;
            goto gm_lb1;
        }
gm_lb15:;
        {
            uint8_t t127 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t128 = (uint8_t)(t127 == ((uint8_t)8ULL));
            if (!t128) {
                goto gm_lb16;
            }
            uint8_t t129 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t130 = (uint8_t)(t129 == ((uint8_t)36ULL));
            if (!t130) {
                goto gm_lb16;
            }
            gm_t9qkh0rsooc8d t131;
            GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)1ULL));
            gm_ts6oqppjh0ba3 t132;
            GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t132 + 1), t131);
            gm_tjsp7bhdn2e8j t133;
            GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t133 + 1), t132);
            gm_t6k157sild47t t134;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t134), t133);
            ((uint8_t *)&t134)[3] = 1;
            gm_l1 = t134;
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)8ULL));
            if (!t136) {
                goto gm_lb17;
            }
            uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t138 = (uint8_t)(t137 == ((uint8_t)37ULL));
            if (!t138) {
                goto gm_lb17;
            }
            gm_t9qkh0rsooc8d t139;
            GM_ST(uint8_t, ((uint8_t *)&t139 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t140;
            GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)0ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t140 + 1), t139);
            gm_tjsp7bhdn2e8j t141;
            GM_ST(uint8_t, ((uint8_t *)&t141 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t141 + 1), t140);
            gm_t6k157sild47t t142;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t142), t141);
            ((uint8_t *)&t142)[3] = 1;
            gm_l1 = t142;
            goto gm_lb1;
        }
gm_lb17:;
        {
            uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t144 = (uint8_t)(t143 == ((uint8_t)8ULL));
            if (!t144) {
                goto gm_lb18;
            }
            uint8_t t145 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t146 = (uint8_t)(t145 == ((uint8_t)38ULL));
            if (!t146) {
                goto gm_lb18;
            }
            gm_t9qkh0rsooc8d t147;
            GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t148;
            GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)1ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t148 + 1), t147);
            gm_tjsp7bhdn2e8j t149;
            GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t149 + 1), t148);
            gm_t6k157sild47t t150;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t150), t149);
            ((uint8_t *)&t150)[3] = 1;
            gm_l1 = t150;
            goto gm_lb1;
        }
gm_lb18:;
        {
            uint8_t t151 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t152 = (uint8_t)(t151 == ((uint8_t)8ULL));
            if (!t152) {
                goto gm_lb19;
            }
            uint8_t t153 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t154 = (uint8_t)(t153 == ((uint8_t)39ULL));
            if (!t154) {
                goto gm_lb19;
            }
            gm_t9qkh0rsooc8d t155;
            GM_ST(uint8_t, ((uint8_t *)&t155 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t156;
            GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)2ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t156 + 1), t155);
            gm_tjsp7bhdn2e8j t157;
            GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t157 + 1), t156);
            gm_t6k157sild47t t158;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t158), t157);
            ((uint8_t *)&t158)[3] = 1;
            gm_l1 = t158;
            goto gm_lb1;
        }
gm_lb19:;
        {
            uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)a0) + 0));
            uint8_t t160 = (uint8_t)(t159 == ((uint8_t)8ULL));
            if (!t160) {
                goto gm_lb20;
            }
            uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)a0) + 8) + 0));
            uint8_t t162 = (uint8_t)(t161 == ((uint8_t)40ULL));
            if (!t162) {
                goto gm_lb20;
            }
            gm_t9qkh0rsooc8d t163;
            GM_ST(uint8_t, ((uint8_t *)&t163 + 0), ((uint8_t)2ULL));
            gm_ts6oqppjh0ba3 t164;
            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)3ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t164 + 1), t163);
            gm_tjsp7bhdn2e8j t165;
            GM_ST(uint8_t, ((uint8_t *)&t165 + 0), ((uint8_t)1ULL));
            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t165 + 1), t164);
            gm_t6k157sild47t t166;
            GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t166), t165);
            ((uint8_t *)&t166)[3] = 1;
            gm_l1 = t166;
            goto gm_lb1;
        }
gm_lb20:;
        {
            gm_t6k157sild47t t167;
            memset(&t167, 0, sizeof t167);
            gm_l1 = t167;
            goto gm_lb1;
        }
gm_lb21:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 4, 58);
    }
gm_lb1:;
    gm_t6k157sild47t t168 = gm_l1;
    F.ret = t168;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t6k157sild47t gm_f_assign_op_0s1u8tb_c(gm_t3fcbuehh3bs2 a0) { return gm_f_assign_op_0s1u8tb(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_attributed_binding_ahead_k9noef4(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_attributed_binding_ahead_k9noef4 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* save */
    uint64_t gm_l2; /* depth */
    GM_STACK_CHECK_SHALLOW(&F, 290u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l3;
    uint8_t gm_l4;
    gm_t3fcbuehh3bs2 gm_l5;
    {
        void * t13 = gm_l0;
        uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 72));
        gm_l1 = t14;
        {
            for (;;) {
                void * t15 = gm_l0;
                gm_f_kind_k239kpg((void *)&gm_l5, t15);
                {
                    {
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t17 = (uint8_t)(t16 == ((uint8_t)7ULL));
                        if (!t17) {
                            goto gm_lb6;
                        }
                        gm_l4 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l4 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 463, 11);
                }
gm_lb5:;
                uint8_t t18 = gm_l4;
                if (!t18) {
                    goto gm_lb2;
                }
                {
                    void * t19 = gm_l0;
                    void * t20 = gm_l0;
                    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 72));
                    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                    if (o23) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 464, 9);
                    uint64_t t24 = r22;
                    GM_ST(uint64_t, (((uint8_t *)t19) + 72), t24);
                    void * t25 = gm_l0;
                    gm_t9qkh0rsooc8d t26;
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)62ULL));
                    uint8_t t27 = gm_f_at_54906rm(t25, t26);
                    if (t27) {
                        gm_l2 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                {
                                    void * t28 = gm_l0;
                                    gm_t3fcbuehh3bs2 t29;
                                    gm_f_kind_k239kpg((void *)&t29, t28);
                                    uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
                                    uint8_t t31 = (uint8_t)(!(t30 == ((uint8_t)9ULL)));
                                    if (!t31) {
                                        goto gm_lb8;
                                    }
                                }
                                {
                                    void * t32 = gm_l0;
                                    gm_t9qkh0rsooc8d t33;
                                    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)62ULL));
                                    uint8_t t34 = gm_f_at_54906rm(t32, t33);
                                    if (t34) {
                                        uint64_t t35 = gm_l2;
                                        uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)1ULL), &r36);
                                        if (o37) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 468, 36);
                                        uint64_t t38 = r36;
                                        gm_l2 = t38;
                                    }
                                    void * t39 = gm_l0;
                                    gm_t9qkh0rsooc8d t40;
                                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)63ULL));
                                    uint8_t t41 = gm_f_at_54906rm(t39, t40);
                                    if (t41) {
                                        uint64_t t42 = gm_l2;
                                        uint64_t x45 = t42;
                                        uint64_t r43 = (uint64_t)(x45 - ((uint64_t)1ULL)); bool o44 = r43 > x45;
                                        if (o44) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 469, 36);
                                        uint64_t t46 = r43;
                                        gm_l2 = t46;
                                    }
                                    void * t47 = gm_l0;
                                    void * t48 = gm_l0;
                                    uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)t48) + 72));
                                    uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                                    if (o51) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 470, 17);
                                    uint64_t t52 = r50;
                                    GM_ST(uint64_t, (((uint8_t *)t47) + 72), t52);
                                    uint64_t t53 = gm_l2;
                                    uint8_t t54 = ((t53 == ((uint64_t)0ULL)));
                                    if (t54) {
                                        goto gm_lb8;
                                    }
                                }
gm_lb10:;
                            }
                        }
gm_lb8:;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t55 = gm_l0;
        uint8_t t56 = gm_f_binding_ahead_cjedtav(t55);
        gm_l3 = t56;
    }
    {
        void * t58 = gm_l0;
        uint64_t t59 = gm_l1;
        GM_ST(uint64_t, (((uint8_t *)t58) + 72), t59);
    }
gm_lb1:;
    uint8_t t60 = gm_l3;
    F.ret = t60;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_binding_ahead_cjedtav(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_binding_ahead_cjedtav F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 257u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = gm_f_nth_is_name_oqhoobd(t2, ((uint64_t)0ULL));
    uint8_t t4 = (uint8_t)!t3;
    if (t4) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t5 = gm_l0;
        gm_t3fcbuehh3bs2 t6;
        gm_f_nth_c0r2nvs((void *)&t6, t5, ((uint64_t)1ULL));
        gm_t9qkh0rsooc8d t7;
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)55ULL));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)56ULL));
        gm_t3fcbuehh3bs2 t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t7);
        gm_t3fcbuehh3bs2 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t11 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 8), t8);
        gm_t3fcbuehh3bs2 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t12 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t12 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t12 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 8), t9);
        gm_t41cj6gvba3r8 t13;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t13 + 0), t10);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t13 + 32), t11);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t13 + 64), t12);
        uint8_t t14 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t13) + 0, ((uint8_t *)&t6))) t14 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t13) + 32, ((uint8_t *)&t6))) t14 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t13) + 64, ((uint8_t *)&t6))) t14 = 1;
        uint8_t t15 = (uint8_t)(t14);
        F.ret = t15;
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_block_of_svjcjuv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_block_of_svjcjuv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        {
            uint8_t t4 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 8) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)43ULL));
            if (!t5) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)&F.l1) + 8) + 8), 40);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 40);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ir0h3tc((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l3);
        void * t8 = gm_l0;
        uint32_t t9 = gm_f_next_id_a7upaf4(t8);
        void * t10 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t11 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        gm_tafvjh6cpln4f t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t12 + 8), t10);
        gm_t3u9fpb8pe342 t13;
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t9);
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t13 + 8), t12);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t13 + 128), t11);
        gm_b0_1 t14 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t7, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t15 = gm_l0;
        uint32_t t16 = gm_f_next_id_a7upaf4(t15);
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 0), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 8), t17);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 24), t18);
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
inline __attribute__((aligned(4))) void gm_f_block_of_svjcjuv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_block_of_svjcjuv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 394u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    {
        {
            uint8_t t4 = GM_LD(uint8_t, ((((uint8_t *)&F.l1) + 8) + 0));
            uint8_t t5 = (uint8_t)(t4 == ((uint8_t)43ULL));
            if (!t5) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((((uint8_t *)&F.l1) + 8) + 8), 40);
            }
            {
                memmove(gm_out, ((uint8_t *)&F.l2), 40);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t6;
        gm_f_list_ir0h3tc_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t6;
    }
    {
        void * t7 = (void *)((uint8_t *)&F.l3);
        void * t8 = gm_l0;
        uint32_t t9 = gm_f_next_id_a7upaf4(t8);
        void * t10 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t11 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        gm_tafvjh6cpln4f t12;
        memset(&t12, 0, sizeof t12);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t12 + 8), t10);
        gm_t3u9fpb8pe342 t13;
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t9);
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t13 + 8), t12);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t13 + 128), t11);
        gm_b0_1 t14 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t7, &t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t15 = gm_l0;
        uint32_t t16 = gm_f_next_id_a7upaf4(t15);
        gm_b16_8 t17 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t18 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 80));
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 0), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 8), t17);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t79rbdv4rafe5 *)gm_out) + 24), t18);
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
extern __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_dg5dnnc(void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_cond_seq_last_semi_from_u5uv59c(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cond_seq_last_semi_from_u5uv59c F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* start */
    uint64_t gm_l2; /* depth */
    gm_tf5srh4mp4b3i gm_l3; /* last */
    uint64_t gm_l4; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 473u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l5;
    uint64_t t19 = gm_l1;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
    uint8_t t22 = (t19 >= t21);
    if (t22) {
        gm_l5 = ((uint8_t)1);
    } else {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, (((uint8_t *)t23) + 8));
        uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 8) + 8));
        uint64_t t26 = gm_l1;
        if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srcp33bek143l58, 673, 31);
        gm_t9qkh0rsooc8d t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)62ULL));
        gm_t3fcbuehh3bs2 t28 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t24) + (uintptr_t)t26 * 48));
        uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&t28) + 0));
        uint8_t t30 = (uint8_t)(t29 == ((uint8_t)8ULL));
        if (t30) {
            gm_t9qkh0rsooc8d t31 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t28) + 8));
            t30 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t31), ((uint8_t *)&t27));
        }
        uint8_t t32 = (uint8_t)(!t30);
        gm_t3fcbuehh3bs2 t33;
        GM_ST(uint8_t, (uint8_t *)&t33 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t33 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t33 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t33 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t33 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t33 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t33 + 8), t27);
        gm_l5 = t32;
    }
    uint8_t t34 = gm_l5;
    if (t34) {
        gm_tf5srh4mp4b3i t35;
        memset(&t35, 0, sizeof t35);
        F.ret = t35;
        goto gm_fret;
    }
    gm_l2 = ((uint64_t)0ULL);
    gm_tf5srh4mp4b3i t36;
    memset(&t36, 0, sizeof t36);
    gm_l3 = t36;
    uint64_t t37 = gm_l1;
    gm_l4 = t37;
    {
        for (;;) {
            uint64_t t38 = gm_l4;
            void * t39 = gm_l0;
            uint64_t t40 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
            uint8_t t41 = (t38 < t40);
            if (!t41) {
                goto gm_lb1;
            }
            {
                void * t42 = gm_l0;
                void * t43 = GM_LD(void *, (((uint8_t *)t42) + 8));
                uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 8) + 8));
                uint64_t t45 = gm_l4;
                if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcp33bek143l58, 678, 15);
                {
                    {
                        {
                            {
                                uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)8ULL));
                                if (!t47) {
                                    goto gm_lb7;
                                }
                                uint8_t t48 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)62ULL));
                                if (!t49) {
                                    goto gm_lb7;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t51 = (uint8_t)(t50 == ((uint8_t)8ULL));
                                if (!t51) {
                                    goto gm_lb8;
                                }
                                uint8_t t52 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)64ULL));
                                if (!t53) {
                                    goto gm_lb8;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t55 = (uint8_t)(t54 == ((uint8_t)8ULL));
                                if (!t55) {
                                    goto gm_lb9;
                                }
                                uint8_t t56 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)66ULL));
                                if (!t57) {
                                    goto gm_lb9;
                                }
                                goto gm_lb6;
                            }
gm_lb9:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        uint64_t t58 = gm_l2;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 679, 74);
                        uint64_t t61 = r59;
                        gm_l2 = t61;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        {
                            {
                                uint8_t t62 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
                                if (!t63) {
                                    goto gm_lb12;
                                }
                                uint8_t t64 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)63ULL));
                                if (!t65) {
                                    goto gm_lb12;
                                }
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t67 = (uint8_t)(t66 == ((uint8_t)8ULL));
                                if (!t67) {
                                    goto gm_lb13;
                                }
                                uint8_t t68 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t69 = (uint8_t)(t68 == ((uint8_t)65ULL));
                                if (!t69) {
                                    goto gm_lb13;
                                }
                                goto gm_lb11;
                            }
gm_lb13:;
                            {
                                uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
                                if (!t71) {
                                    goto gm_lb14;
                                }
                                uint8_t t72 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                                uint8_t t73 = (uint8_t)(t72 == ((uint8_t)67ULL));
                                if (!t73) {
                                    goto gm_lb14;
                                }
                                goto gm_lb11;
                            }
gm_lb14:;
                            goto gm_lb10;
                        }
gm_lb11:;
                        uint64_t t74 = gm_l2;
                        uint64_t x77 = t74;
                        uint64_t r75 = (uint64_t)(x77 - ((uint64_t)1ULL)); bool o76 = r75 > x77;
                        if (o76) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 681, 17);
                        uint64_t t78 = r75;
                        gm_l2 = t78;
                        uint64_t t79 = gm_l2;
                        uint8_t t80 = ((t79 == ((uint64_t)0ULL)));
                        if (t80) {
                            gm_tf5srh4mp4b3i t81 = gm_l3;
                            F.ret = t81;
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb10:;
                    {
                        uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                        uint8_t t83 = (uint8_t)(t82 == ((uint8_t)8ULL));
                        if (!t83) {
                            goto gm_lb15;
                        }
                        uint8_t t84 = GM_LD(uint8_t, (((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 8) + 0));
                        uint8_t t85 = (uint8_t)(t84 == ((uint8_t)58ULL));
                        if (!t85) {
                            goto gm_lb15;
                        }
                        uint64_t t86 = gm_l2;
                        uint8_t t87 = ((t86 == ((uint64_t)1ULL)));
                        if (t87) {
                            uint64_t t88 = gm_l4;
                            gm_tf5srh4mp4b3i t89;
                            GM_ST(uint8_t, (uint8_t *)&t89 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t89 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t89 + 12, 0);
                            GM_ST(uint64_t, ((uint8_t *)&t89), t88);
                            ((uint8_t *)&t89)[8] = 1;
                            gm_l3 = t89;
                        }
                        goto gm_lb4;
                    }
gm_lb15:;
                    {
                        uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t43) + (uintptr_t)t45 * 48) + 0));
                        uint8_t t91 = (uint8_t)(t90 == ((uint8_t)9ULL));
                        if (!t91) {
                            goto gm_lb16;
                        }
                        gm_tf5srh4mp4b3i t92;
                        memset(&t92, 0, sizeof t92);
                        F.ret = t92;
                        goto gm_fret;
                    }
gm_lb16:;
                    {
                        goto gm_lb4;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 678, 9);
                }
gm_lb4:;
                uint64_t t93 = gm_l4;
                uint64_t r94; bool o95 = __builtin_add_overflow(t93, ((uint64_t)1ULL), &r94);
                if (o95) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 688, 9);
                uint64_t t96 = r94;
                gm_l4 = t96;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t97;
    memset(&t97, 0, sizeof t97);
    F.ret = t97;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_fn_3rhg9rp(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_3rhg9rp F;
    GM_STACK_CHECK(&F, 167u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tdr614s65srq8 gm_l1;
    uint8_t gm_l2;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_cond_part_5vg3hu1 *)((&F.h)->up))->l0));
        gm_f_parse_pattern_mggn9o4((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_tdr614s65srq8 *)gm_out), 0, sizeof (*(gm_tdr614s65srq8 *)gm_out));
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 64);
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_cond_part_5vg3hu1 *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)22ULL));
    uint8_t t6 = gm_f_at_54906rm(t4, t5);
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_cond_part_5vg3hu1 *)((&F.h)->up))->l0));
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)55ULL));
        uint8_t t9 = gm_f_at_54906rm(t7, t8);
        gm_l2 = t9;
    }
    uint8_t t10 = gm_l2;
    if (t10) {
        gm_tchftectkig9o t11 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 0;
        GM_ST(gm_tchftectkig9o, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), t11);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_tdr614s65srq8 *)gm_out), 0, sizeof (*(gm_tdr614s65srq8 *)gm_out));
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_fn_ea33ol4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_ea33ol4 F;
    GM_STACK_CHECK(&F, 447u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tdr614s65srq8 gm_l1;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_pattern_binding_llafqnj *)((&F.h)->up))->l0));
        gm_f_parse_pattern_mggn9o4((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_tdr614s65srq8 *)gm_out), 0, sizeof (*(gm_tdr614s65srq8 *)gm_out));
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 64);
    }
    {
        void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_pattern_binding_llafqnj *)((&F.h)->up))->l0));
        gm_t3fcbuehh3bs2 t5;
        gm_f_kind_k239kpg((void *)&t5, t4);
        gm_t9qkh0rsooc8d t6;
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)55ULL));
        gm_t9qkh0rsooc8d t7;
        GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)54ULL));
        gm_t9qkh0rsooc8d t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)56ULL));
        gm_t9qkh0rsooc8d t9;
        GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)22ULL));
        gm_t3fcbuehh3bs2 t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t10 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t10 + 8), t6);
        gm_t3fcbuehh3bs2 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t11 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11 + 8), t7);
        gm_t3fcbuehh3bs2 t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t12 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t12 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t12 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t12 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t12 + 8), t8);
        gm_t3fcbuehh3bs2 t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t13 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 12, 0);
        GM_ST(uint64_t, (uint8_t *)&t13 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t13 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)8ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t13 + 8), t9);
        gm_t72hb7duiv9b4 t14;
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t14 + 0), t10);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t14 + 32), t11);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t14 + 64), t12);
        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t14 + 96), t13);
        uint8_t t15 = 0;
        if (gm_eqt7ftn1841u(((uint8_t *)&t14) + 0, ((uint8_t *)&t5))) t15 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t14) + 32, ((uint8_t *)&t5))) t15 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t14) + 64, ((uint8_t *)&t5))) t15 = 1;
        if (gm_eqt7ftn1841u(((uint8_t *)&t14) + 96, ((uint8_t *)&t5))) t15 = 1;
        uint8_t t16 = (uint8_t)(t15);
        if (t16) {
            gm_tchftectkig9o t17 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l0));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 0;
            GM_ST(gm_tchftectkig9o, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), t17);
            goto gm_fdone;
        }
    }
    {
        memset(&(*(gm_tdr614s65srq8 *)gm_out), 0, sizeof (*(gm_tdr614s65srq8 *)gm_out));
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_fn_p541mtq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_p541mtq F;
    GM_STACK_CHECK(&F, 182u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tdr614s65srq8 gm_l1;
    uint8_t gm_l2;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arm_h86all4 *)((&F.h)->up))->l0));
        gm_f_parse_pattern_mggn9o4((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_tdr614s65srq8 *)gm_out), 0, sizeof (*(gm_tdr614s65srq8 *)gm_out));
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 64);
    }
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arm_h86all4 *)((&F.h)->up))->l0));
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)60ULL));
    uint8_t t6 = gm_f_at_54906rm(t4, t5);
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arm_h86all4 *)((&F.h)->up))->l0));
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_smglbbtmdmip2));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
        uint8_t t9 = gm_f_at_word_18dnh5f(t7, t8);
        gm_l2 = t9;
    }
    uint8_t t10 = gm_l2;
    if (t10) {
        gm_tchftectkig9o t11 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 0;
        GM_ST(gm_tchftectkig9o, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), t11);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_tdr614s65srq8 *)gm_out), 0, sizeof (*(gm_tdr614s65srq8 *)gm_out));
        ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tdr614s65srq8 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_fn_pehop12(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_fn_pehop12 F;
    GM_STACK_CHECK(&F, 111u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tad5e93bv0e6n gm_l1;
    {
        void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l0));
        gm_f_parse_arm_h86all4((void *)&gm_l1, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
    if (t3) {
    } else {
        gm_t9qkh0rsooc8d t4;
        ((uint8_t *)&t4)[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&t4 + 1), GM_ZERO(gm_b0_1));
        F.ret = t4;
        goto gm_fret;
    }
    {
        memmove(((uint8_t *)&F.l0), (((uint8_t *)&gm_l1) + 8), 56);
    }
    {
        void * t5 = (void *)((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l1);
        gm_b0_1 t6 = gm_f_push_bpovr2k((void *)NULL, cx, NULL, t5, &(*(gm_tndsf0a4f4lj0 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_parse_arms_24fl9da *)((&F.h)->up))->l0));
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&F.l0) + 48));
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_sj486prdcn2go));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(13));
    gm_t9qkh0rsooc8d t10;
    GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)57ULL));
    gm_b0_1 t11 = gm_f_end_member_14ofua7((void *)NULL, cx, NULL, t7, t10, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t9qkh0rsooc8d t12;
    ((uint8_t *)&t12)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t12 + 1), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_missing_semi_ovd1mee(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_missing_semi_ovd1mee F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* close */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK(&F, 480u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)6ULL));
    uint8_t t6 = gm_f_at_kw_p0r3sr9(t4, t5);
    if (t6) {
        {
            gm_tl874t2atnlh3 t7 = gm_l2;
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sl4ar79uq2fob));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(98));
            gm_t4gut2c9fj1kt t9;
            gm_f_error_s6hn871((void *)&t9, (void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t9;
        }
        void * t10 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sci97eob80e74));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(10));
        gm_tl874t2atnlh3 t12 = gm_l2;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_spi47lg4tr80j));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(2));
        gm_b0_1 t14 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t10, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t15 = gm_l0;
            gm_b0_1 t16 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t15, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t17 = gm_l0;
        gm_tl874t2atnlh3 t18 = gm_l2;
        gm_t9qkh0rsooc8d t19 = gm_l1;
        gm_b16_8 t20 = gm_f_punct_text_ov4r40u(t19);
        void * t21 = gm_l0;
        gm_t3fcbuehh3bs2 t22;
        gm_f_kind_k239kpg((void *)&t22, t21);
        gm_b16_8 t23 = gm_f_describe_rhl0asi((void *)NULL, cx, NULL, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 16), t23);
        gm_b16_8 t25 = gm_f_format_l794u8n((void *)NULL, cx, NULL, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_b0_1 t27 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t17, t18, t26);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_missing_semi_ovd1mee_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_missing_semi_ovd1mee F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* close */
    gm_tl874t2atnlh3 gm_l2; /* at */
    GM_STACK_CHECK(&F, 480u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t2));
    gm_l2 = t3;
    void * t4 = gm_l0;
    gm_t9qkh0rsooc8d t5;
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)6ULL));
    uint8_t t6 = gm_f_at_kw_p0r3sr9(t4, t5);
    if (t6) {
        {
            gm_tl874t2atnlh3 t7 = gm_l2;
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_sl4ar79uq2fob));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(98));
            gm_t4gut2c9fj1kt t9;
            gm_f_error_s6hn871_sso7d0d((void *)&t9, (void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t9;
        }
        void * t10 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_sci97eob80e74));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(10));
        gm_tl874t2atnlh3 t12 = gm_l2;
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_spi47lg4tr80j));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(2));
        gm_b0_1 t14 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t10, t11, t12, t13);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t15 = gm_l0;
            gm_b0_1 t16 = gm_f_fail_diag_u0q4kp3_sso7d0d((void *)NULL, cx, NULL, t15, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        void * t17 = gm_l0;
        gm_tl874t2atnlh3 t18 = gm_l2;
        gm_t9qkh0rsooc8d t19 = gm_l1;
        gm_b16_8 t20 = gm_f_punct_text_ov4r40u(t19);
        void * t21 = gm_l0;
        gm_t3fcbuehh3bs2 t22;
        gm_f_kind_k239kpg((void *)&t22, t21);
        gm_b16_8 t23 = gm_f_describe_rhl0asi_sso7d0d((void *)NULL, cx, NULL, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t6j6smj7qoctu t24;
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 0), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 16), t23);
        gm_b16_8 t25 = gm_f_format_l794u8n_sso7d0d((void *)NULL, cx, NULL, &t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
        gm_b0_1 t27 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t17, t18, t26);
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
inline __attribute__((aligned(4))) uint8_t gm_f_names_place_orfurq9(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_names_place_orfurq9 F;
    void * gm_l0; /* pat */
    gm_tagc77imt2chm gm_l1; /* x */
    gm_b16_8 gm_l2; /* args */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 216u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    void * t21 = gm_l0;
    {
        {
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)1ULL));
                    if (!t23) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
                    uint8_t t25 = (uint8_t)(t24 == ((uint8_t)0ULL));
                    if (!t25) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)8ULL));
            if (!t27) {
                goto gm_lb6;
            }
            memmove(((uint8_t *)&gm_l1), ((((uint8_t *)t21) + 8) + 8), 32);
            {
                {
                    uint8_t t28 = (uint8_t)(((((uint8_t *)&gm_l1) + 8))[16] != 0);
                    if (t28) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 174, 17);
            }
gm_lb7:;
            uint8_t t29 = gm_l8;
            if (t29) {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l1));
                {
                    {
                        uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
                        uint8_t t32 = (uint8_t)(t31 == ((uint8_t)8ULL));
                        if (!t32) {
                            goto gm_lb11;
                        }
                        gm_l9 = ((uint8_t)0);
                        goto gm_lb10;
                    }
gm_lb11:;
                    {
                        gm_l9 = ((uint8_t)1);
                        goto gm_lb10;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 174, 36);
                }
gm_lb10:;
                uint8_t t33 = gm_l9;
                gm_l7 = t33;
            } else {
                gm_l7 = ((uint8_t)0);
            }
            uint8_t t34 = gm_l7;
            gm_l6 = t34;
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)t21) + 8) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)9ULL));
            if (!t36) {
                goto gm_lb13;
            }
            gm_b16_8 t37 = GM_LD(gm_b16_8, ((((uint8_t *)t21) + 8) + 8));
            gm_l2 = t37;
            gm_b16_8 t38 = gm_l2;
            gm_l3 = t38;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t39 = gm_l4;
                    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t41 = (t39 < t40);
                    if (!t41) {
                        goto gm_lb14;
                    }
                    {
                        void * t42 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t44 = gm_l4;
                        {
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)t42) + (uintptr_t)t44 * 120), 120);
                                void * t45 = (void *)(((uint8_t *)&F.l5) + 40);
                                uint8_t t46 = gm_f_names_place_orfurq9(t45);
                                uint8_t t47 = (uint8_t)!t46;
                                if (t47) {
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
                                goto gm_lb17;
                            }
gm_lb18:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 176, 9);
                        }
gm_lb17:;
                    }
gm_lb16:;
                    uint64_t t48 = gm_l4;
                    uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t49;
                }
            }
gm_lb14:;
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb13:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 172, 55);
    }
gm_lb1:;
    uint8_t t50 = gm_l6;
    F.ret = t50;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_arm_h86all4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_arm_h86all4 F;
    uint32_t gm_l1; /* start */
    void * gm_l3; /* guard */
    uint8_t gm_l5; /* block_like */
    GM_STACK_CHECK(&F, 892u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tdr614s65srq8 gm_l7;
    gm_t5asan7c3lidi gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_tvsta7bc9agmp gm_l11;
    gm_t5asan7c3lidi gm_l12;
    void * t5 = F.l0;
    uint32_t t6 = gm_f_lo_fp82gt4(t5);
    gm_l1 = t6;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_jfj8aoh((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t7;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l2);
        void * t9 = F.l0;
        gm_f_parse_pattern_mggn9o4((void *)&gm_l7, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
        if (t10) {
        } else {
            memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
            ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t11 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t8, &(*(gm_tchftectkig9o *)(((uint8_t *)&gm_l7) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_l3 = ((void *)0);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t13 = F.l0;
                gm_b16_8 t14;
                GM_ST(void *, (uint8_t *)&t14, (void *)(gm_smglbbtmdmip2));
                GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(5));
                uint8_t t15 = gm_f_at_word_18dnh5f(t13, t14);
                if (t15) {
                    {
                        void * t16 = F.l0;
                        gm_tm4pc0emhrv1g t17;
                        gm_f_bump_q2i40re((void *)&t17, t16);
                    }
                    {
                        void * t18 = F.l0;
                        gm_f_parse_expr_bkb2n6e((void *)&gm_l8, (void *)NULL, cx, NULL, t18);
                        if (gm_unw.kind) {
                            goto gm_ll12;
                        }
                    }
                    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                    if (t19) {
                    } else {
                        memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
                        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t20 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l8) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ll12;
                        }
                        gm_l3 = t20;
                    }
                    void * t21 = F.l0;
                    gm_b16_8 t22;
                    GM_ST(void *, (uint8_t *)&t22, (void *)(gm_s007q61b9uph0));
                    GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(32));
                    gm_t9qkh0rsooc8d t23;
                    GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)60ULL));
                    gm_t0u0j6voh3loe t24 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t21, t23, t22);
                    if (gm_unw.kind) {
                        goto gm_ll12;
                    }
                    gm_l9 = t24;
                    uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t25) {
                    } else {
                        memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
                        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
                    goto gm_lb1;
                }
                void * t27 = F.l0;
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_scnb11g2ghrd0));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(34));
                gm_t9qkh0rsooc8d t29;
                GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)60ULL));
                gm_t0u0j6voh3loe t30 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t27, t29, t28);
                if (gm_unw.kind) {
                    goto gm_ll12;
                }
                gm_l10 = t30;
                uint8_t t31 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                if (t31) {
                } else {
                    memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
                    ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
                {
                    void * t33 = F.l0;
                    gm_closure t34 = ((gm_closure){(void *)gm_f_fn_p541mtq, (void *)&F.h, cx});
                    gm_f_speculate_j6q99ri((void *)&gm_l11, (void *)NULL, cx, NULL, t33, t34);
                    if (gm_unw.kind) {
                        goto gm_ll12;
                    }
                }
                uint8_t t35 = (uint8_t)((((uint8_t *)&gm_l11))[64] != 0);
                if (t35) {
                    memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l11), 64);
                } else {
                    goto gm_lb1;
                }
                {
                    void * t36 = (void *)((uint8_t *)&F.l2);
                    gm_b0_1 t37 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t36, &(*(gm_tchftectkig9o *)((uint8_t *)&F.l4)));
                    if (gm_unw.kind) {
                        goto gm_ll12;
                    }
                }
            }
gm_lb3:;
        }
    }
    goto gm_ls38;
gm_ll12:;
    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
    if (gm_unw.kind == GM_BREAK) {
    gm_unw.kind = GM_NONE; goto gm_lb1; }
    if (gm_unw.kind == GM_CONTINUE) {
    gm_unw.kind = GM_NONE; goto gm_lb3; }
    }
    goto gm_lad;
gm_ls38:;
gm_lb1:;
    void * t39 = F.l0;
    uint8_t t40 = gm_f_starts_block_like_8e0988t(t39);
    gm_l5 = t40;
    {
        void * t41 = F.l0;
        gm_f_parse_seq_expr_6up60aa((void *)&gm_l12, (void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t42) {
    } else {
        memset(&(*(gm_tad5e93bv0e6n *)gm_out), 0, sizeof (*(gm_tad5e93bv0e6n *)gm_out));
        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l12) + 8), 96);
    }
    {
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t44 = gm_l3;
        void * t45 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t46 = F.l0;
        uint32_t t47 = gm_l1;
        gm_tl874t2atnlh3 t48 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t46, t47));
        gm_tndsf0a4f4lj0 t49;
        GM_ST(uint32_t, (uint8_t *)&t49 + 44, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t43);
        GM_ST(void *, ((uint8_t *)&t49 + 16), t44);
        GM_ST(void *, ((uint8_t *)&t49 + 24), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t49 + 32), t48);
        uint8_t t50 = gm_l5;
        gm_taotsjen1vpbb t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 52, 0);
        GM_ST(gm_tndsf0a4f4lj0, ((uint8_t *)&t51 + 0), t49);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 48), t50);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out))[0] = 0;
        GM_ST(gm_taotsjen1vpbb, ((uint8_t *)&(*(gm_tad5e93bv0e6n *)gm_out) + 8), t51);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_arms_24fl9da_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_parse_binding_ojaae7v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_binding_ojaae7v F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l3; /* ty */
    gm_t9qkh0rsooc8d gm_l4; /* kind */
    void * gm_l5; /* init */
    GM_STACK_CHECK(&F, 746u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l6;
    gm_t4jn8fl3lmk5k gm_l7;
    gm_t5asan7c3lidi gm_l8;
    gm_t5asan7c3lidi gm_l9;
    uint8_t gm_l10;
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_mho6jfm((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t12;
    }
    {
        void * t13 = (void *)((uint8_t *)&F.l2);
        void * t14 = gm_l0;
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s1pvh8pfrs3ir));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(6));
        gm_f_parse_name_figjvbe((void *)&gm_l6, (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t16) {
        } else {
            memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
            ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t17 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t13, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l6) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t18 = gm_l0;
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)57ULL));
            uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = (void *)((uint8_t *)&F.l2);
                void * t22 = gm_l0;
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s1pvh8pfrs3ir));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(6));
                gm_f_parse_name_figjvbe((void *)&gm_l7, (void *)NULL, cx, NULL, t22, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t24) {
                } else {
                    memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                    ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t25 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t21, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l7) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_l3 = ((void *)0);
    gm_t9qkh0rsooc8d t26;
    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
    gm_l4 = t26;
    void * t27 = gm_l0;
    gm_t9qkh0rsooc8d t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)54ULL));
    uint8_t t29 = gm_f_eat_qmock9g(t27, t28);
    if (t29) {
        gm_t9qkh0rsooc8d t30;
        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
        gm_l4 = t30;
    } else {
        void * t31 = gm_l0;
        gm_t9qkh0rsooc8d t32;
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)55ULL));
        uint8_t t33 = gm_f_eat_qmock9g(t31, t32);
        if (t33) {
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
            gm_l4 = t34;
        } else {
            void * t35 = gm_l0;
            gm_t9qkh0rsooc8d t36;
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)56ULL));
            uint8_t t37 = gm_f_eat_qmock9g(t35, t36);
            if (t37) {
                {
                    void * t38 = gm_l0;
                    gm_f_parse_type_2m93dtq((void *)&gm_l8, (void *)NULL, cx, NULL, t38);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t39) {
                } else {
                    memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                    ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t40 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l8) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l3 = t40;
                }
                void * t41 = gm_l0;
                gm_t9qkh0rsooc8d t42;
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)56ULL));
                uint8_t t43 = gm_f_eat_qmock9g(t41, t42);
                if (t43) {
                    gm_t9qkh0rsooc8d t44;
                    GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                    gm_l4 = t44;
                } else {
                    void * t45 = gm_l0;
                    gm_t9qkh0rsooc8d t46;
                    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)22ULL));
                    uint8_t t47 = gm_f_eat_qmock9g(t45, t46);
                    if (t47) {
                        gm_t9qkh0rsooc8d t48;
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)1ULL));
                        gm_l4 = t48;
                    } else {
                        void * t49 = gm_l0;
                        gm_b16_8 t50;
                        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sp796mgrgp4mj));
                        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(44));
                        gm_b0_1 t51 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t49, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
            } else {
                void * t52 = gm_l0;
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sk2sae8qmnmbb));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(30));
                gm_b0_1 t54 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t52, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
    }
    {
        void * t55 = gm_l0;
        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_f_parse_rhs_9susfpi((void *)&gm_l9, (void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t57) {
    } else {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t58 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l9) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t58;
    }
    {
        {
            gm_t9qkh0rsooc8d t59 = gm_l4;
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&t59) + 0));
            uint8_t t61 = (uint8_t)((t60 == ((uint8_t)0ULL)));
            if (!t61) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t62;
            GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
            {
                {
                    uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                    if (t63) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 80, 27);
            }
gm_lb6:;
            uint8_t t64 = gm_l10;
            if (!t64) {
                goto gm_lb5;
            }
            void * t65 = gm_l5;
            void * t66 = gm_f_generic_type_function_r93le2n((void *)NULL, cx, NULL, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t66;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t67 = gm_l0;
        uint32_t t68 = gm_f_next_id_a7upaf4(t67);
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t70 = gm_l3;
        gm_t9qkh0rsooc8d t71 = gm_l4;
        void * t72 = gm_l5;
        void * t73 = gm_l0;
        uint32_t t74 = gm_l1;
        gm_tl874t2atnlh3 t75 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t73, t74));
        gm_tv2uf4leil5hq t76;
        GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t76 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t76 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t76 + 36, 0);
        GM_ST(uint32_t, (uint8_t *)&t76 + 60, 0);
        GM_ST(uint32_t, ((uint8_t *)&t76 + 0), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t76 + 8), t69);
        GM_ST(void *, ((uint8_t *)&t76 + 24), t70);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76 + 32), t71);
        GM_ST(void *, ((uint8_t *)&t76 + 40), t72);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t76 + 48), t75);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 0;
        GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), t76);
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
__attribute__((aligned(4))) void gm_f_parse_binding_ojaae7v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_binding_ojaae7v F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l3; /* ty */
    gm_t9qkh0rsooc8d gm_l4; /* kind */
    void * gm_l5; /* init */
    GM_STACK_CHECK(&F, 746u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4jn8fl3lmk5k gm_l6;
    gm_t4jn8fl3lmk5k gm_l7;
    gm_t5asan7c3lidi gm_l8;
    gm_t5asan7c3lidi gm_l9;
    uint8_t gm_l10;
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_mho6jfm_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t12;
    }
    {
        void * t13 = (void *)((uint8_t *)&F.l2);
        void * t14 = gm_l0;
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_s1pvh8pfrs3ir));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(6));
        gm_f_parse_name_figjvbe_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t14, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
        if (t16) {
        } else {
            memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
            ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t17 = gm_f_push_s5rtia7_sso7d0d((void *)NULL, cx, NULL, t13, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l6) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t18 = gm_l0;
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)57ULL));
            uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
            if (!t20) {
                goto gm_lb1;
            }
            {
                void * t21 = (void *)((uint8_t *)&F.l2);
                void * t22 = gm_l0;
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(gm_s1pvh8pfrs3ir));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(6));
                gm_f_parse_name_figjvbe_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t22, t23);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t24 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t24) {
                } else {
                    memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                    ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t25 = gm_f_push_s5rtia7_sso7d0d((void *)NULL, cx, NULL, t21, &(*(gm_t08olq97rscn3 *)(((uint8_t *)&gm_l7) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    gm_l3 = ((void *)0);
    gm_t9qkh0rsooc8d t26;
    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
    gm_l4 = t26;
    void * t27 = gm_l0;
    gm_t9qkh0rsooc8d t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)54ULL));
    uint8_t t29 = gm_f_eat_qmock9g(t27, t28);
    if (t29) {
        gm_t9qkh0rsooc8d t30;
        GM_ST(uint8_t, ((uint8_t *)&t30 + 0), ((uint8_t)0ULL));
        gm_l4 = t30;
    } else {
        void * t31 = gm_l0;
        gm_t9qkh0rsooc8d t32;
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)55ULL));
        uint8_t t33 = gm_f_eat_qmock9g(t31, t32);
        if (t33) {
            gm_t9qkh0rsooc8d t34;
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
            gm_l4 = t34;
        } else {
            void * t35 = gm_l0;
            gm_t9qkh0rsooc8d t36;
            GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)56ULL));
            uint8_t t37 = gm_f_eat_qmock9g(t35, t36);
            if (t37) {
                {
                    void * t38 = gm_l0;
                    gm_f_parse_type_2m93dtq_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t38);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                if (t39) {
                } else {
                    memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                    ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t40 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l8) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l3 = t40;
                }
                void * t41 = gm_l0;
                gm_t9qkh0rsooc8d t42;
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)56ULL));
                uint8_t t43 = gm_f_eat_qmock9g(t41, t42);
                if (t43) {
                    gm_t9qkh0rsooc8d t44;
                    GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
                    gm_l4 = t44;
                } else {
                    void * t45 = gm_l0;
                    gm_t9qkh0rsooc8d t46;
                    GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)22ULL));
                    uint8_t t47 = gm_f_eat_qmock9g(t45, t46);
                    if (t47) {
                        gm_t9qkh0rsooc8d t48;
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)1ULL));
                        gm_l4 = t48;
                    } else {
                        void * t49 = gm_l0;
                        gm_b16_8 t50;
                        GM_ST(void *, (uint8_t *)&t50, (void *)(gm_sp796mgrgp4mj));
                        GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(44));
                        gm_b0_1 t51 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t49, t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                }
            } else {
                void * t52 = gm_l0;
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_sk2sae8qmnmbb));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(30));
                gm_b0_1 t54 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t52, t53);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
                ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
    }
    {
        void * t55 = gm_l0;
        uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_f_parse_rhs_9susfpi_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t55, t56);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t57) {
    } else {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t58 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l9) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t58;
    }
    {
        {
            gm_t9qkh0rsooc8d t59 = gm_l4;
            uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&t59) + 0));
            uint8_t t61 = (uint8_t)((t60 == ((uint8_t)0ULL)));
            if (!t61) {
                goto gm_lb5;
            }
            gm_t9qkh0rsooc8d t62;
            GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)0ULL));
            {
                {
                    uint8_t t63 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
                    if (t63) {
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
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 80, 27);
            }
gm_lb6:;
            uint8_t t64 = gm_l10;
            if (!t64) {
                goto gm_lb5;
            }
            void * t65 = gm_l5;
            void * t66 = gm_f_generic_type_function_r93le2n_sso7d0d((void *)NULL, cx, NULL, t65);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t66;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t67 = gm_l0;
        uint32_t t68 = gm_f_next_id_a7upaf4(t67);
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t70 = gm_l3;
        gm_t9qkh0rsooc8d t71 = gm_l4;
        void * t72 = gm_l5;
        void * t73 = gm_l0;
        uint32_t t74 = gm_l1;
        gm_tl874t2atnlh3 t75 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t73, t74));
        gm_tv2uf4leil5hq t76;
        GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
        GM_ST(uint8_t, (uint8_t *)&t76 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t76 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t76 + 36, 0);
        GM_ST(uint32_t, (uint8_t *)&t76 + 60, 0);
        GM_ST(uint32_t, ((uint8_t *)&t76 + 0), t68);
        GM_ST(gm_b16_8, ((uint8_t *)&t76 + 8), t69);
        GM_ST(void *, ((uint8_t *)&t76 + 24), t70);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t76 + 32), t71);
        GM_ST(void *, ((uint8_t *)&t76 + 40), t72);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t76 + 48), t75);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 0;
        GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), t76);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_parse_block_body_1juv37t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_block_tpg3f1i F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* stmts */
    GM_STACK_CHECK(&F, 245u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l3;
    gm_t9qkh0rsooc8d gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    void * t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s5dpb04jti9nb));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(16));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t7 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t4, t6, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
    void * t10 = gm_l0;
    gm_t9qkh0rsooc8d t11 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t11;
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = gm_f_parse_block_body_1juv37t((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    void * t15 = gm_l0;
    gm_f_leave_rb20u32(t15);
    {
        void * t16 = gm_l0;
        uint32_t t17 = gm_f_next_id_a7upaf4(t16);
        gm_b16_8 t18 = gm_l2;
        void * t19 = gm_l0;
        uint32_t t20 = gm_l1;
        gm_tl874t2atnlh3 t21 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t19, t20));
        gm_t79rbdv4rafe5 t22;
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t22 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 8), t18);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t22 + 24), t21);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 0;
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), t22);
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
inline __attribute__((aligned(4))) void gm_f_parse_block_tpg3f1i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_block_tpg3f1i F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l2; /* stmts */
    GM_STACK_CHECK(&F, 245u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t0u0j6voh3loe gm_l3;
    gm_t9qkh0rsooc8d gm_l4;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    void * t4 = gm_l0;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_s5dpb04jti9nb));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(16));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t7 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t4, t6, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t7;
    uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t8) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l3) + 4));
    void * t10 = gm_l0;
    gm_t9qkh0rsooc8d t11 = gm_f_enter_5bf793b_sso7d0d((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t11;
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t13 = gm_l0;
    gm_b16_8 t14 = gm_f_parse_block_body_1juv37t_sso7d0d((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    void * t15 = gm_l0;
    gm_f_leave_rb20u32(t15);
    {
        void * t16 = gm_l0;
        uint32_t t17 = gm_f_next_id_a7upaf4(t16);
        gm_b16_8 t18 = gm_l2;
        void * t19 = gm_l0;
        uint32_t t20 = gm_l1;
        gm_tl874t2atnlh3 t21 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t19, t20));
        gm_t79rbdv4rafe5 t22;
        GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t22 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t22 + 0), t17);
        GM_ST(gm_b16_8, ((uint8_t *)&t22 + 8), t18);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t22 + 24), t21);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 0;
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), t22);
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
inline __attribute__((aligned(4))) void gm_f_parse_body_ceee9qv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_body_ceee9qv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toubi40nq8q34 gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_elem_0jqgk59((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 144);
    }
    {
        void * t4 = gm_l0;
        gm_t5si4verbkncp t5;
        gm_f_stmt_expr_vt80l79((void *)&t5, (void *)NULL, cx, NULL, t4, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t5);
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
inline __attribute__((aligned(4))) void gm_f_parse_body_ceee9qv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_body_ceee9qv F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toubi40nq8q34 gm_l2;
    {
        void * t2 = gm_l0;
        gm_f_parse_elem_0jqgk59_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t3 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t3) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l1), (((uint8_t *)&gm_l2) + 8), 144);
    }
    {
        void * t4 = gm_l0;
        gm_t5si4verbkncp t5;
        gm_f_stmt_expr_vt80l79_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, t4, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t5);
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
inline __attribute__((aligned(4))) void gm_f_parse_branch_cq0ln75(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_branch_cq0ln75 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l1;
    gm_t9qkh0rsooc8d gm_l2;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)66ULL));
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    if (t4) {
        void * t5 = gm_l0;
        gm_f_parse_block_tpg3f1i((void *)&(*(gm_toc4mrkn2e7o9 *)gm_out), (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)60ULL));
    uint8_t t8 = gm_f_eat_qmock9g(t6, t7);
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = gm_l0;
        gm_f_parse_body_ceee9qv((void *)&gm_l1, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
        if (t11) {
        } else {
            memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
            ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t79rbdv4rafe5 t12;
        gm_f_block_of_svjcjuv((void *)&t12, (void *)NULL, cx, NULL, t9, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l1) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 0;
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), t12);
        goto gm_fdone;
    }
    void * t13 = gm_l0;
    gm_t9qkh0rsooc8d t14 = gm_f_reject_assign_after_cond_utj4j69((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s12o1r7qdgr7d));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(31));
    gm_b0_1 t18 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
    ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_parse_branch_cq0ln75_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_branch_cq0ln75 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 232u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l1;
    gm_t9qkh0rsooc8d gm_l2;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)66ULL));
    uint8_t t4 = gm_f_at_54906rm(t2, t3);
    if (t4) {
        void * t5 = gm_l0;
        gm_f_parse_block_tpg3f1i_sso7d0d((void *)&(*(gm_toc4mrkn2e7o9 *)gm_out), (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    void * t6 = gm_l0;
    gm_t9qkh0rsooc8d t7;
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)60ULL));
    uint8_t t8 = gm_f_eat_qmock9g(t6, t7);
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = gm_l0;
        gm_f_parse_body_ceee9qv_sso7d0d((void *)&gm_l1, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l1))[0] != 0);
        if (t11) {
        } else {
            memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
            ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t79rbdv4rafe5 t12;
        gm_f_block_of_svjcjuv_sso7d0d((void *)&t12, (void *)NULL, cx, NULL, t9, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l1) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 0;
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), t12);
        goto gm_fdone;
    }
    void * t13 = gm_l0;
    gm_t9qkh0rsooc8d t14 = gm_f_reject_assign_after_cond_utj4j69_sso7d0d((void *)NULL, cx, NULL, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t14;
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
        ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s12o1r7qdgr7d));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(31));
    gm_b0_1 t18 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_toc4mrkn2e7o9 *)gm_out), 0, sizeof (*(gm_toc4mrkn2e7o9 *)gm_out));
    ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out))[0] = 1;
    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toc4mrkn2e7o9 *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_6sk4htm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_6sk4htm F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l6; /* x */
    void * gm_l7; /* value */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l9;
    uint8_t gm_l10;
    void * t13 = gm_l0;
    uint32_t t14 = gm_f_lo_fp82gt4(t13);
    gm_l1 = t14;
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_v5d1o9b((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t15;
    }
    void * t16 = gm_l0;
    void * t17 = (void *)((uint8_t *)&F.l2);
    gm_t9qkh0rsooc8d t18 = gm_f_parse_cond_parts_ohqkl5k((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t18;
    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t19) {
    } else {
        memset(&(*(gm_t4jn8fl3lmk5k *)gm_out), 0, sizeof (*(gm_t4jn8fl3lmk5k *)gm_out));
        ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t21 = (t20 > ((uint64_t)1ULL));
    if (t21) {
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_l3 = t22;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t23 = gm_l4;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t25 = (t23 < t24);
                if (!t25) {
                    goto gm_lb1;
                }
                {
                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t28 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t26) + (uintptr_t)t28 * 80), 80);
                            {
                                {
                                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
                                    if (!t30) {
                                        goto gm_lb7;
                                    }
                                    void * t31 = GM_LD(void *, (((uint8_t *)&F.l5) + 8));
                                    gm_l6 = t31;
                                    void * t32 = gm_l6;
                                    gm_l8 = t32;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
                                    if (!t34) {
                                        goto gm_lb8;
                                    }
                                    void * t35 = GM_LD(void *, ((((uint8_t *)&F.l5) + 8) + 64));
                                    gm_l7 = t35;
                                    void * t36 = gm_l7;
                                    gm_l8 = t36;
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 125, 18);
                            }
gm_lb6:;
                            void * t37 = gm_l8;
                            {
                                {
                                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)13ULL));
                                    if (!t39) {
                                        goto gm_lb10;
                                    }
                                    uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 8) + 8) + 0));
                                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)21ULL));
                                    if (!t41) {
                                        goto gm_lb10;
                                    }
                                    gm_l10 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l10 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 129, 16);
                            }
gm_lb9:;
                            uint8_t t42 = gm_l10;
                            if (t42) {
                                void * t43 = gm_l0;
                                void * t44 = gm_l8;
                                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                                gm_b16_8 t46;
                                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_snemlnnsbdb13));
                                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(45));
                                gm_b0_1 t47 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t43, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 124, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t48 = gm_l4;
                uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t49;
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t51 = gm_l0;
        uint32_t t52 = gm_l1;
        gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t51, t52));
        gm_t08olq97rscn3 t54;
        GM_ST(uint32_t, (uint8_t *)&t54 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t50);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 16), t53);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out))[0] = 0;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 8), t54);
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_6sk4htm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_6sk4htm F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    void * gm_l6; /* x */
    void * gm_l7; /* value */
    void * gm_l8; /* e */
    GM_STACK_CHECK(&F, 379u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qkh0rsooc8d gm_l9;
    uint8_t gm_l10;
    void * t13 = gm_l0;
    uint32_t t14 = gm_f_lo_fp82gt4(t13);
    gm_l1 = t14;
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_v5d1o9b_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t15;
    }
    void * t16 = gm_l0;
    void * t17 = (void *)((uint8_t *)&F.l2);
    gm_t9qkh0rsooc8d t18 = gm_f_parse_cond_parts_ohqkl5k_sso7d0d((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t18;
    uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t19) {
    } else {
        memset(&(*(gm_t4jn8fl3lmk5k *)gm_out), 0, sizeof (*(gm_t4jn8fl3lmk5k *)gm_out));
        ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t21 = (t20 > ((uint64_t)1ULL));
    if (t21) {
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_l3 = t22;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t23 = gm_l4;
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t25 = (t23 < t24);
                if (!t25) {
                    goto gm_lb1;
                }
                {
                    void * t26 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t28 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t26) + (uintptr_t)t28 * 80), 80);
                            {
                                {
                                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
                                    if (!t30) {
                                        goto gm_lb7;
                                    }
                                    void * t31 = GM_LD(void *, (((uint8_t *)&F.l5) + 8));
                                    gm_l6 = t31;
                                    void * t32 = gm_l6;
                                    gm_l8 = t32;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                {
                                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)0ULL));
                                    if (!t34) {
                                        goto gm_lb8;
                                    }
                                    void * t35 = GM_LD(void *, ((((uint8_t *)&F.l5) + 8) + 64));
                                    gm_l7 = t35;
                                    void * t36 = gm_l7;
                                    gm_l8 = t36;
                                    goto gm_lb6;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 125, 18);
                            }
gm_lb6:;
                            void * t37 = gm_l8;
                            {
                                {
                                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t37) + 8) + 0));
                                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)13ULL));
                                    if (!t39) {
                                        goto gm_lb10;
                                    }
                                    uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 8) + 8) + 0));
                                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)21ULL));
                                    if (!t41) {
                                        goto gm_lb10;
                                    }
                                    gm_l10 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l10 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 129, 16);
                            }
gm_lb9:;
                            uint8_t t42 = gm_l10;
                            if (t42) {
                                void * t43 = gm_l0;
                                void * t44 = gm_l8;
                                gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t44) + 80));
                                gm_b16_8 t46;
                                GM_ST(void *, (uint8_t *)&t46, (void *)(gm_snemlnnsbdb13));
                                GM_ST(uintptr_t, (uint8_t *)&t46 + 8, (uintptr_t)(45));
                                gm_b0_1 t47 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t43, t45, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 124, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t48 = gm_l4;
                uint64_t t49 = (uint64_t)((uint64_t)t48 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t49;
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        void * t51 = gm_l0;
        uint32_t t52 = gm_l1;
        gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t51, t52));
        gm_t08olq97rscn3 t54;
        GM_ST(uint32_t, (uint8_t *)&t54 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t54 + 0), t50);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t54 + 16), t53);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out))[0] = 0;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t4jn8fl3lmk5k *)gm_out) + 8), t54);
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_part_5vg3hu1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_part_5vg3hu1 F;
    gm_tl874t2atnlh3 gm_l3; /* at */
    GM_STACK_CHECK(&F, 995u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_t5asan7c3lidi gm_l6;
    {
        memset(&F.l1, 0, sizeof F.l1);
    }
    void * t4 = F.l0;
    uint8_t t5 = gm_f_pattern_binds_ahead_o32bumc(t4);
    if (t5) {
        void * t6 = F.l0;
        gm_closure t7 = ((gm_closure){(void *)gm_f_fn_3rhg9rp, (void *)&F.h, cx});
        gm_f_speculate_j6q99ri((void *)&F.l1, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l1))[64] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&F.l1), 64);
            }
            void * t9 = F.l0;
            gm_t9qkh0rsooc8d t10;
            GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)55ULL));
            uint8_t t11 = gm_f_at_54906rm(t9, t10);
            if (t11) {
                void * t12 = F.l0;
                gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t12));
                gm_l3 = t13;
                void * t14 = (void *)((uint8_t *)&F.l2);
                uint8_t t15 = gm_f_names_place_orfurq9(t14);
                if (t15) {
                    void * t16 = F.l0;
                    gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 48));
                    gm_b16_8 t18;
                    GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sch7oi3mtumqk));
                    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(121));
                    gm_b0_1 t19 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t16, t17, t18);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_t5uop15rhathn *)gm_out), 0, sizeof (*(gm_t5uop15rhathn *)gm_out));
                    ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    gm_tl874t2atnlh3 t20 = gm_l3;
                    gm_b16_8 t21;
                    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s0egga7ba3f9g));
                    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(60));
                    gm_t4gut2c9fj1kt t22;
                    gm_f_error_s6hn871((void *)&t22, (void *)NULL, cx, NULL, t20, t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l4 = t22;
                }
                void * t23 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s4kh79b1n92pm));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(9));
                gm_tl874t2atnlh3 t25 = gm_l3;
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sh0j2ggs1vvoa));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(1));
                gm_b0_1 t27 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t23, t24, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t28 = F.l0;
                    gm_b0_1 t29 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t28, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t30 = F.l0;
                gm_tm4pc0emhrv1g t31;
                gm_f_bump_q2i40re((void *)&t31, t30);
            }
            {
                void * t32 = F.l0;
                gm_tchftectkig9o t33 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l2));
                gm_f_parse_expr_bkb2n6e((void *)&gm_l5, (void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                if (t34) {
                } else {
                    memset(&(*(gm_t5uop15rhathn *)gm_out), 0, sizeof (*(gm_t5uop15rhathn *)gm_out));
                    ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                void * t35 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tcjm0mtpapvvu t36;
                GM_ST(gm_tchftectkig9o, ((uint8_t *)&t36 + 0), t33);
                GM_ST(void *, ((uint8_t *)&t36 + 64), t35);
                gm_tdbtfpmsagqs6 t37;
                GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tcjm0mtpapvvu, ((uint8_t *)&t37 + 8), t36);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 0;
                GM_ST(gm_tdbtfpmsagqs6, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), t37);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t38 = F.l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l6, (void *)NULL, cx, NULL, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t39) {
    } else {
        memset(&(*(gm_t5uop15rhathn *)gm_out), 0, sizeof (*(gm_t5uop15rhathn *)gm_out));
        ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t40 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l6) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdbtfpmsagqs6 t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t41 + 8), t40);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 0;
        GM_ST(gm_tdbtfpmsagqs6, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), t41);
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_part_5vg3hu1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_part_5vg3hu1 F;
    gm_tl874t2atnlh3 gm_l3; /* at */
    GM_STACK_CHECK(&F, 995u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_t5asan7c3lidi gm_l6;
    {
        memset(&F.l1, 0, sizeof F.l1);
    }
    void * t4 = F.l0;
    uint8_t t5 = gm_f_pattern_binds_ahead_o32bumc(t4);
    if (t5) {
        void * t6 = F.l0;
        gm_closure t7 = ((gm_closure){(void *)gm_f_fn_3rhg9rp, (void *)&F.h, cx});
        gm_f_speculate_j6q99ri_sso7d0d((void *)&F.l1, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l1))[64] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l2), ((uint8_t *)&F.l1), 64);
            }
            void * t9 = F.l0;
            gm_t9qkh0rsooc8d t10;
            GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)55ULL));
            uint8_t t11 = gm_f_at_54906rm(t9, t10);
            if (t11) {
                void * t12 = F.l0;
                gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t12));
                gm_l3 = t13;
                void * t14 = (void *)((uint8_t *)&F.l2);
                uint8_t t15 = gm_f_names_place_orfurq9(t14);
                if (t15) {
                    void * t16 = F.l0;
                    gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 48));
                    gm_b16_8 t18;
                    GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sch7oi3mtumqk));
                    GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(121));
                    gm_b0_1 t19 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t16, t17, t18);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    memset(&(*(gm_t5uop15rhathn *)gm_out), 0, sizeof (*(gm_t5uop15rhathn *)gm_out));
                    ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    gm_tl874t2atnlh3 t20 = gm_l3;
                    gm_b16_8 t21;
                    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s0egga7ba3f9g));
                    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(60));
                    gm_t4gut2c9fj1kt t22;
                    gm_f_error_s6hn871_sso7d0d((void *)&t22, (void *)NULL, cx, NULL, t20, t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l4 = t22;
                }
                void * t23 = (void *)((uint8_t *)&F.l4);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(gm_s4kh79b1n92pm));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(9));
                gm_tl874t2atnlh3 t25 = gm_l3;
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sh0j2ggs1vvoa));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(1));
                gm_b0_1 t27 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t23, t24, t25, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t28 = F.l0;
                    gm_b0_1 t29 = gm_f_report_diag_big1nsf_sso7d0d((void *)NULL, cx, NULL, t28, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t30 = F.l0;
                gm_tm4pc0emhrv1g t31;
                gm_f_bump_q2i40re((void *)&t31, t30);
            }
            {
                void * t32 = F.l0;
                gm_tchftectkig9o t33 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l2));
                gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
                if (t34) {
                } else {
                    memset(&(*(gm_t5uop15rhathn *)gm_out), 0, sizeof (*(gm_t5uop15rhathn *)gm_out));
                    ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                void * t35 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tcjm0mtpapvvu t36;
                GM_ST(gm_tchftectkig9o, ((uint8_t *)&t36 + 0), t33);
                GM_ST(void *, ((uint8_t *)&t36 + 64), t35);
                gm_tdbtfpmsagqs6 t37;
                GM_ST(uint8_t, (uint8_t *)&t37 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t37 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t37 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tcjm0mtpapvvu, ((uint8_t *)&t37 + 8), t36);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 0;
                GM_ST(gm_tdbtfpmsagqs6, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), t37);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t38 = F.l0;
        gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t39) {
    } else {
        memset(&(*(gm_t5uop15rhathn *)gm_out), 0, sizeof (*(gm_t5uop15rhathn *)gm_out));
        ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t40 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l6) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdbtfpmsagqs6 t41;
        memset(&t41, 0, sizeof t41);
        GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t41 + 8), t40);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out))[0] = 0;
        GM_ST(gm_tdbtfpmsagqs6, ((uint8_t *)&(*(gm_t5uop15rhathn *)gm_out) + 8), t41);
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_parse_cond_parts_ohqkl5k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_parse_cond_parts_ohqkl5k F;
    void * gm_l0; /* p */
    void * gm_l1; /* parts */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK(&F, 175u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5uop15rhathn gm_l3;
    {
        void * t7 = gm_l0;
        gm_toh0ootodhjue t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 1), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t9 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t7, GM_CONV(gm_cs3cuou245tr5f, t8)));
        gm_l2 = t9;
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t10 = gm_l1;
                        void * t11 = gm_l0;
                        gm_f_parse_cond_part_5vg3hu1((void *)&gm_l3, (void *)NULL, cx, NULL, t11);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
                        if (t12) {
                        } else {
                            gm_t9qkh0rsooc8d t13;
                            ((uint8_t *)&t13)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&t13 + 1), GM_ZERO(gm_b0_1));
                            F.ret = t13;
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t14 = gm_f_push_eb7kbhp((void *)NULL, cx, NULL, t10, &(*(gm_tdbtfpmsagqs6 *)(((uint8_t *)&gm_l3) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t15 = gm_l0;
                    gm_t9qkh0rsooc8d t16;
                    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
                    uint8_t t17 = gm_f_eat_kw_tvv0v3e(t15, t16);
                    uint8_t t18 = (uint8_t)!t17;
                    if (t18) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
    }
    {
        void * t20 = gm_l0;
        gm_toh0ootodhjue t21 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t20) + 128), t21);
    }
    goto gm_ls22;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t24 = gm_l0;
        gm_toh0ootodhjue t25 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t24) + 128), t25);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls22:;
gm_lb1:;
    gm_t9qkh0rsooc8d t26;
    ((uint8_t *)&t26)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t26 + 1), GM_ZERO(gm_b0_1));
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_parse_cond_parts_ohqkl5k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_parse_cond_parts_ohqkl5k F;
    void * gm_l0; /* p */
    void * gm_l1; /* parts */
    gm_toh0ootodhjue gm_l2; /* old */
    GM_STACK_CHECK(&F, 175u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5uop15rhathn gm_l3;
    {
        void * t7 = gm_l0;
        gm_toh0ootodhjue t8;
        GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 1), ((uint8_t)1));
        GM_ST(uint8_t, ((uint8_t *)&t8 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t9 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t7, GM_CONV(gm_cs3cuou245tr5f, t8)));
        gm_l2 = t9;
        {
            for (;;) {
                if (!((uint8_t)1)) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t10 = gm_l1;
                        void * t11 = gm_l0;
                        gm_f_parse_cond_part_5vg3hu1_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t11);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
                        if (t12) {
                        } else {
                            gm_t9qkh0rsooc8d t13;
                            ((uint8_t *)&t13)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&t13 + 1), GM_ZERO(gm_b0_1));
                            F.ret = t13;
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t14 = gm_f_push_eb7kbhp_sso7d0d((void *)NULL, cx, NULL, t10, &(*(gm_tdbtfpmsagqs6 *)(((uint8_t *)&gm_l3) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t15 = gm_l0;
                    gm_t9qkh0rsooc8d t16;
                    GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)0ULL));
                    uint8_t t17 = gm_f_eat_kw_tvv0v3e(t15, t16);
                    uint8_t t18 = (uint8_t)!t17;
                    if (t18) {
                        goto gm_lb2;
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
    }
    {
        void * t20 = gm_l0;
        gm_toh0ootodhjue t21 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t20) + 128), t21);
    }
    goto gm_ls22;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t24 = gm_l0;
        gm_toh0ootodhjue t25 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t24) + 128), t25);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls22:;
gm_lb1:;
    gm_t9qkh0rsooc8d t26;
    ((uint8_t *)&t26)[0] = 0;
    GM_ST(gm_b0_1, ((uint8_t *)&t26 + 1), GM_ZERO(gm_b0_1));
    F.ret = t26;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_cond_seq_p18qrb0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_seq_p18qrb0 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* last */
    gm_toh0ootodhjue gm_l2; /* old */
    gm_t08olq97rscn3 gm_l4; /* cond */
    GM_STACK_CHECK(&F, 904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tttd8uv612cnc gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    gm_t4jn8fl3lmk5k gm_l7;
    gm_toubi40nq8q34 gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    gm_t4jn8fl3lmk5k gm_l10;
    gm_t0u0j6voh3loe gm_l11;
    {
        void * t7 = gm_l0;
        gm_tf5srh4mp4b3i t8 = gm_f_cond_seq_last_semi_dg5dnnc(t7);
        gm_l6 = t8;
        uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
        if (t9) {
            uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
            gm_l1 = t10;
        } else {
            gm_b16_8 t11 = gm_f_empty_slice_vj3ckdj();
            void * t12 = gm_l0;
            gm_f_parse_cond_6sk4htm((void *)&gm_l7, (void *)NULL, cx, NULL, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t13) {
            } else {
                memset(&(*(gm_tb74r8q5tp5pa *)gm_out), 0, sizeof (*(gm_tb74r8q5tp5pa *)gm_out));
                ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_t08olq97rscn3 t14 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l7) + 8));
            gm_tttd8uv612cnc t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t11);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t15 + 16), t14);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 0;
            GM_ST(gm_tttd8uv612cnc, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), t15);
            goto gm_fdone;
        }
        {
            void * t16 = gm_l0;
            gm_tm4pc0emhrv1g t17;
            gm_f_bump_q2i40re((void *)&t17, t16);
        }
        void * t18 = gm_l0;
        gm_toh0ootodhjue t19;
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t19 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t19 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t20 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t18, GM_CONV(gm_cs3cuou245tr5f, t19)));
        gm_l2 = t20;
        {
            gm_trqfvmjtt4sij t21;
            gm_f_list_ir0h3tc((void *)&t21, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
            F.l3 = t21;
        }
        {
            for (;;) {
                void * t22 = gm_l0;
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 72));
                uint64_t t24 = gm_l1;
                uint8_t t25 = (t23 < t24);
                if (!t25) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t26 = (void *)((uint8_t *)&F.l3);
                        void * t27 = gm_l0;
                        gm_f_parse_elem_0jqgk59((void *)&gm_l8, (void *)NULL, cx, NULL, t27);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                        if (t28) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t29 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t26, &(*(gm_t3u9fpb8pe342 *)(((uint8_t *)&gm_l8) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t30 = gm_l0;
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_su5aphvk91ma7));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(43));
                    gm_t9qkh0rsooc8d t32;
                    GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)58ULL));
                    gm_t0u0j6voh3loe t33 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t30, t32, t31);
                    if (gm_unw.kind) {
                        goto gm_ld6_1;
                    }
                    gm_l9 = t33;
                    uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t34) {
                    } else {
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld6_1;
                    }
                    gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
                }
gm_lb4:;
            }
        }
gm_lb2:;
        {
            void * t36 = gm_l0;
            gm_f_parse_cond_6sk4htm((void *)&gm_l10, (void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
        }
        uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t37) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        {
            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l10) + 8), 32);
        }
        void * t38 = gm_l0;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sesv28ieetg4r));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(31));
        gm_t9qkh0rsooc8d t40;
        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t41 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t38, t40, t39);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l11 = t41;
        uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
        if (t42) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l11) + 4));
        {
            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_t08olq97rscn3 t45 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 0), t44);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l5 + 16), t45);
        }
    }
    {
        void * t47 = gm_l0;
        gm_toh0ootodhjue t48 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t47) + 128), t48);
    }
    goto gm_ls49;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t51 = gm_l0;
        gm_toh0ootodhjue t52 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t51) + 128), t52);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls49:;
gm_lb1:;
    {
        gm_tttd8uv612cnc t53 = GM_LD(gm_tttd8uv612cnc, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 0;
        GM_ST(gm_tttd8uv612cnc, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), t53);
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
inline __attribute__((aligned(4))) void gm_f_parse_cond_seq_p18qrb0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_cond_seq_p18qrb0 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* last */
    gm_toh0ootodhjue gm_l2; /* old */
    gm_t08olq97rscn3 gm_l4; /* cond */
    GM_STACK_CHECK(&F, 904u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tttd8uv612cnc gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    gm_t4jn8fl3lmk5k gm_l7;
    gm_toubi40nq8q34 gm_l8;
    gm_t0u0j6voh3loe gm_l9;
    gm_t4jn8fl3lmk5k gm_l10;
    gm_t0u0j6voh3loe gm_l11;
    {
        void * t7 = gm_l0;
        gm_tf5srh4mp4b3i t8 = gm_f_cond_seq_last_semi_dg5dnnc(t7);
        gm_l6 = t8;
        uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
        if (t9) {
            uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
            gm_l1 = t10;
        } else {
            gm_b16_8 t11 = gm_f_empty_slice_vj3ckdj();
            void * t12 = gm_l0;
            gm_f_parse_cond_6sk4htm_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t13) {
            } else {
                memset(&(*(gm_tb74r8q5tp5pa *)gm_out), 0, sizeof (*(gm_tb74r8q5tp5pa *)gm_out));
                ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_t08olq97rscn3 t14 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l7) + 8));
            gm_tttd8uv612cnc t15;
            GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t11);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t15 + 16), t14);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 0;
            GM_ST(gm_tttd8uv612cnc, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), t15);
            goto gm_fdone;
        }
        {
            void * t16 = gm_l0;
            gm_tm4pc0emhrv1g t17;
            gm_f_bump_q2i40re((void *)&t17, t16);
        }
        void * t18 = gm_l0;
        gm_toh0ootodhjue t19;
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t19 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t19 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t20 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t18, GM_CONV(gm_cs3cuou245tr5f, t19)));
        gm_l2 = t20;
        {
            gm_trqfvmjtt4sij t21;
            gm_f_list_ir0h3tc_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
            F.l3 = t21;
        }
        {
            for (;;) {
                void * t22 = gm_l0;
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 72));
                uint64_t t24 = gm_l1;
                uint8_t t25 = (t23 < t24);
                if (!t25) {
                    goto gm_lb2;
                }
                {
                    {
                        void * t26 = (void *)((uint8_t *)&F.l3);
                        void * t27 = gm_l0;
                        gm_f_parse_elem_0jqgk59_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t27);
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                        uint8_t t28 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
                        if (t28) {
                        } else {
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld6_1;
                        }
                        gm_b0_1 t29 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t26, &(*(gm_t3u9fpb8pe342 *)(((uint8_t *)&gm_l8) + 8)));
                        if (gm_unw.kind) {
                            goto gm_ld6_1;
                        }
                    }
                    void * t30 = gm_l0;
                    gm_b16_8 t31;
                    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_su5aphvk91ma7));
                    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(43));
                    gm_t9qkh0rsooc8d t32;
                    GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)58ULL));
                    gm_t0u0j6voh3loe t33 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t30, t32, t31);
                    if (gm_unw.kind) {
                        goto gm_ld6_1;
                    }
                    gm_l9 = t33;
                    uint8_t t34 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t34) {
                    } else {
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld6_1;
                    }
                    gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l9) + 4));
                }
gm_lb4:;
            }
        }
gm_lb2:;
        {
            void * t36 = gm_l0;
            gm_f_parse_cond_6sk4htm_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t36);
            if (gm_unw.kind) {
                goto gm_ld6_1;
            }
        }
        uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t37) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        {
            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l10) + 8), 32);
        }
        void * t38 = gm_l0;
        gm_b16_8 t39;
        GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sesv28ieetg4r));
        GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(31));
        gm_t9qkh0rsooc8d t40;
        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)63ULL));
        gm_t0u0j6voh3loe t41 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t38, t40, t39);
        if (gm_unw.kind) {
            goto gm_ld6_1;
        }
        gm_l11 = t41;
        uint8_t t42 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
        if (t42) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld6_1;
        }
        gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l11) + 4));
        {
            gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            gm_t08olq97rscn3 t45 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l5 + 0), t44);
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&gm_l5 + 16), t45);
        }
    }
    {
        void * t47 = gm_l0;
        gm_toh0ootodhjue t48 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t47) + 128), t48);
    }
    goto gm_ls49;
gm_ld6_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t51 = gm_l0;
        gm_toh0ootodhjue t52 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t51) + 128), t52);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls49:;
gm_lb1:;
    {
        gm_tttd8uv612cnc t53 = GM_LD(gm_tttd8uv612cnc, ((uint8_t *)&gm_l5));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out))[0] = 0;
        GM_ST(gm_tttd8uv612cnc, ((uint8_t *)&(*(gm_tb74r8q5tp5pa *)gm_out) + 8), t53);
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
inline __attribute__((aligned(4))) void gm_f_parse_elem_0jqgk59(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_elem_0jqgk59 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 632u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3u9fpb8pe342 gm_l3;
    gm_t9qkh0rsooc8d gm_l4;
    gm_t2r7ck70p94ua gm_l5;
    {
        void * t4 = gm_l0;
        uint32_t t5 = gm_f_lo_fp82gt4(t4);
        gm_l1 = t5;
        void * t6 = gm_l0;
        gm_t9qkh0rsooc8d t7 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t7;
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t8) {
        } else {
            memset(&(*(gm_toubi40nq8q34 *)gm_out), 0, sizeof (*(gm_toubi40nq8q34 *)gm_out));
            ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t9 = gm_l0;
            gm_f_parse_elem_kind_fblajg1((void *)&gm_l5, (void *)NULL, cx, NULL, t9);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t10) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 120);
        }
        {
            void * t11 = gm_l0;
            uint32_t t12 = gm_f_next_id_a7upaf4(t11);
            void * t13 = gm_l0;
            uint32_t t14 = gm_l1;
            gm_tafvjh6cpln4f t15 = GM_LD(gm_tafvjh6cpln4f, ((uint8_t *)&F.l2));
            gm_tl874t2atnlh3 t16 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t13, t14));
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 140, 0);
            GM_ST(uint32_t, ((uint8_t *)&gm_l3 + 0), t12);
            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&gm_l3 + 8), t15);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l3 + 128), t16);
        }
    }
    {
        void * t18 = gm_l0;
        gm_f_leave_rb20u32(t18);
    }
    goto gm_ls19;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t21 = gm_l0;
        gm_f_leave_rb20u32(t21);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls19:;
gm_lb1:;
    {
        gm_t3u9fpb8pe342 t22 = GM_LD(gm_t3u9fpb8pe342, ((uint8_t *)&gm_l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out))[0] = 0;
        GM_ST(gm_t3u9fpb8pe342, ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 8), t22);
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
inline __attribute__((aligned(4))) void gm_f_parse_elem_0jqgk59_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_elem_0jqgk59 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    GM_STACK_CHECK(&F, 632u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3u9fpb8pe342 gm_l3;
    gm_t9qkh0rsooc8d gm_l4;
    gm_t2r7ck70p94ua gm_l5;
    {
        void * t4 = gm_l0;
        uint32_t t5 = gm_f_lo_fp82gt4(t4);
        gm_l1 = t5;
        void * t6 = gm_l0;
        gm_t9qkh0rsooc8d t7 = gm_f_enter_5bf793b_sso7d0d((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t7;
        uint8_t t8 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
        if (t8) {
        } else {
            memset(&(*(gm_toubi40nq8q34 *)gm_out), 0, sizeof (*(gm_toubi40nq8q34 *)gm_out));
            ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t9 = gm_l0;
            gm_f_parse_elem_kind_fblajg1_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t9);
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
        }
        uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
        if (t10) {
        } else {
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 120);
        }
        {
            void * t11 = gm_l0;
            uint32_t t12 = gm_f_next_id_a7upaf4(t11);
            void * t13 = gm_l0;
            uint32_t t14 = gm_l1;
            gm_tafvjh6cpln4f t15 = GM_LD(gm_tafvjh6cpln4f, ((uint8_t *)&F.l2));
            gm_tl874t2atnlh3 t16 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t13, t14));
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 4, 0);
            GM_ST(uint32_t, (uint8_t *)&gm_l3 + 140, 0);
            GM_ST(uint32_t, ((uint8_t *)&gm_l3 + 0), t12);
            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&gm_l3 + 8), t15);
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l3 + 128), t16);
        }
    }
    {
        void * t18 = gm_l0;
        gm_f_leave_rb20u32(t18);
    }
    goto gm_ls19;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t21 = gm_l0;
        gm_f_leave_rb20u32(t21);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls19:;
gm_lb1:;
    {
        gm_t3u9fpb8pe342 t22 = GM_LD(gm_t3u9fpb8pe342, ((uint8_t *)&gm_l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out))[0] = 0;
        GM_ST(gm_t3u9fpb8pe342, ((uint8_t *)&(*(gm_toubi40nq8q34 *)gm_out) + 8), t22);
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
__attribute__((aligned(4))) void gm_f_parse_elem_kind_fblajg1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_elem_kind_fblajg1 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* attrs */
    uint8_t gm_l2; /* is_err */
    gm_t08olq97rscn3 gm_l4; /* label */
    gm_tjsp7bhdn2e8j gm_l7; /* op */
    void * gm_l8; /* value */
    gm_b16_8 gm_l10; /* elems */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 4515u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3fcbuehh3bs2 gm_l14;
    gm_tt7ek1a8bopcl gm_l15;
    gm_ta8qa3lgiolvh gm_l16;
    gm_toubi40nq8q34 gm_l17;
    gm_t5q7g12jsm3oo gm_l18;
    gm_toc4mrkn2e7o9 gm_l19;
    gm_t5asan7c3lidi gm_l20;
    gm_t4jn8fl3lmk5k gm_l21;
    gm_t5asan7c3lidi gm_l22;
    gm_t5asan7c3lidi gm_l23;
    gm_ta8qa3lgiolvh gm_l24;
    gm_tsb0jkvp3a17g gm_l25;
    gm_th4q2t8eg7knd gm_l26;
    gm_t5asan7c3lidi gm_l27;
    gm_t6k157sild47t gm_l28;
    gm_t5asan7c3lidi gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    {
        void * t36 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l14, t36);
        {
            {
                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)2ULL));
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint8_t t40 = gm_f_at_reported_kw_name_it872te(t39);
                if (!t40) {
                    goto gm_lb2;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)7ULL));
                if (!t42) {
                    goto gm_lb3;
                }
                void * t43 = gm_l0;
                uint8_t t44 = gm_f_attributed_binding_ahead_k9noef4(t43);
                if (t44) {
                    {
                        void * t45 = gm_l0;
                        gm_f_parse_attrs_imvfdlq((void *)&gm_l15, (void *)NULL, cx, NULL, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                    if (t46) {
                    } else {
                        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                    gm_l1 = t47;
                    {
                        gm_b16_8 t48 = gm_l1;
                        void * t49 = gm_l0;
                        gm_f_parse_binding_ojaae7v((void *)&gm_l16, (void *)NULL, cx, NULL, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                        if (t50) {
                        } else {
                            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        gm_tv2uf4leil5hq t51 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l16) + 8));
                        gm_taiafe1jasg4m t52;
                        GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t48);
                        GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t52 + 16), t51);
                        gm_tafvjh6cpln4f t53;
                        memset(&t53, 0, sizeof t53);
                        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t53 + 8), t52);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t53);
                        goto gm_fdone;
                    }
                }
                goto gm_lb1;
            }
gm_lb3:;
            {
                {
                    {
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t55 = (uint8_t)(t54 == ((uint8_t)2ULL));
                        if (!t55) {
                            goto gm_lb6;
                        }
                        uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
                        if (!t57) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t59 = (uint8_t)(t58 == ((uint8_t)2ULL));
                        if (!t59) {
                            goto gm_lb7;
                        }
                        uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t61 = (uint8_t)(t60 == ((uint8_t)8ULL));
                        if (!t61) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    goto gm_lb4;
                }
gm_lb5:;
                void * t62 = gm_l0;
                gm_t9qkh0rsooc8d t63;
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)8ULL));
                uint8_t t64 = gm_f_at_kw_p0r3sr9(t62, t63);
                gm_l2 = t64;
                {
                    void * t65 = gm_l0;
                    gm_tm4pc0emhrv1g t66;
                    gm_f_bump_q2i40re((void *)&t66, t65);
                }
                {
                    void * t67 = gm_l0;
                    gm_f_parse_elem_0jqgk59((void *)&gm_l17, (void *)NULL, cx, NULL, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                if (t68) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l17) + 8), 144);
                }
                {
                    uint8_t t69 = gm_l2;
                    void * t70 = gm_f_new_0oj2e9g((void *)NULL, cx, NULL, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjnscs7ovli)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tgtub0v94d5u5 t71;
                    GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), t69);
                    GM_ST(void *, ((uint8_t *)&t71 + 8), t70);
                    gm_tafvjh6cpln4f t72;
                    memset(&t72, 0, sizeof t72);
                    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t72 + 8), t71);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t72);
                    goto gm_fdone;
                }
            }
gm_lb4:;
            {
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
                if (!t74) {
                    goto gm_lb8;
                }
                uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)29ULL));
                if (!t76) {
                    goto gm_lb8;
                }
                {
                    void * t77 = gm_l0;
                    gm_f_parse_when_stmt_a9ra0gh((void *)&gm_l18, (void *)NULL, cx, NULL, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t78 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                if (t78) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t79 = gm_f_new_qlsqbft((void *)NULL, cx, NULL, &(*(gm_tt2g4r14evejs *)(((uint8_t *)&gm_l18) + 8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kqhkg2473ub)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tafvjh6cpln4f t80;
                    memset(&t80, 0, sizeof t80);
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)4ULL));
                    GM_ST(void *, ((uint8_t *)&t80 + 8), t79);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t80);
                    goto gm_fdone;
                }
            }
gm_lb8:;
            {
                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t82 = (uint8_t)(t81 == ((uint8_t)2ULL));
                if (!t82) {
                    goto gm_lb9;
                }
                uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t84 = (uint8_t)(t83 == ((uint8_t)30ULL));
                if (!t84) {
                    goto gm_lb9;
                }
                {
                    void * t85 = gm_l0;
                    gm_t1s75i08qtptd t86;
                    memset(&t86, 0, sizeof t86);
                    gm_f_parse_while_gvp1mcm((void *)&(*(gm_t2r7ck70p94ua *)gm_out), (void *)NULL, cx, NULL, t85, &t86);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb9:;
            {
                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t88 = (uint8_t)(t87 == ((uint8_t)8ULL));
                if (!t88) {
                    goto gm_lb10;
                }
                uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t90 = (uint8_t)(t89 == ((uint8_t)66ULL));
                if (!t90) {
                    goto gm_lb10;
                }
                {
                    void * t91 = gm_l0;
                    gm_f_parse_block_tpg3f1i((void *)&gm_l19, (void *)NULL, cx, NULL, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t92 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                if (t92) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    gm_t79rbdv4rafe5 t93 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l19) + 8));
                    gm_tafvjh6cpln4f t94;
                    memset(&t94, 0, sizeof t94);
                    GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t94 + 8), t93);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t94);
                    goto gm_fdone;
                }
            }
gm_lb10:;
            {
                {
                    {
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                        if (!t96) {
                            goto gm_lb13;
                        }
                        uint8_t t97 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t98 = (uint8_t)(t97 == ((uint8_t)13ULL));
                        if (!t98) {
                            goto gm_lb13;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t100 = (uint8_t)(t99 == ((uint8_t)2ULL));
                        if (!t100) {
                            goto gm_lb14;
                        }
                        uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t102 = (uint8_t)(t101 == ((uint8_t)17ULL));
                        if (!t102) {
                            goto gm_lb14;
                        }
                        goto gm_lb12;
                    }
gm_lb14:;
                    {
                        uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                        if (!t104) {
                            goto gm_lb15;
                        }
                        uint8_t t105 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t106 = (uint8_t)(t105 == ((uint8_t)12ULL));
                        if (!t106) {
                            goto gm_lb15;
                        }
                        goto gm_lb12;
                    }
gm_lb15:;
                    {
                        uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)2ULL));
                        if (!t108) {
                            goto gm_lb16;
                        }
                        uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t110 = (uint8_t)(t109 == ((uint8_t)31ULL));
                        if (!t110) {
                            goto gm_lb16;
                        }
                        goto gm_lb12;
                    }
gm_lb16:;
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    void * t111 = gm_l0;
                    gm_f_parse_primary_1vvr4ji((void *)&gm_l20, (void *)NULL, cx, NULL, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                if (t112) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t113 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l20) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tafvjh6cpln4f t114;
                    memset(&t114, 0, sizeof t114);
                    GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)2ULL));
                    GM_ST(void *, ((uint8_t *)&t114 + 8), t113);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t114);
                    goto gm_fdone;
                }
            }
gm_lb11:;
            {
                uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t116 = (uint8_t)(t115 == ((uint8_t)0ULL));
                if (!t116) {
                    goto gm_lb17;
                }
                {
                    {
                        void * t117 = gm_l0;
                        gm_t9qkh0rsooc8d t118;
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)56ULL));
                        uint8_t t119 = gm_f_nth_is_3fgqmcb(t117, ((uint64_t)1ULL), t118);
                        if (!t119) {
                            goto gm_lb19;
                        }
                        {
                            void * t120 = gm_l0;
                            gm_t3fcbuehh3bs2 t121;
                            gm_f_nth_c0r2nvs((void *)&t121, t120, ((uint64_t)2ULL));
                            gm_t9qkh0rsooc8d t122;
                            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)12ULL));
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)30ULL));
                            gm_t9qkh0rsooc8d t124;
                            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)31ULL));
                            gm_t3fcbuehh3bs2 t125;
                            GM_ST(uint8_t, (uint8_t *)&t125 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t125 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t125 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t125 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t125 + 8), t122);
                            gm_t3fcbuehh3bs2 t126;
                            GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t126 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t126 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t126 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t126 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t126 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t126 + 8), t123);
                            gm_t3fcbuehh3bs2 t127;
                            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t127 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t127 + 8), t124);
                            gm_t41cj6gvba3r8 t128;
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 0), t125);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 32), t126);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 64), t127);
                            uint8_t t129 = 0;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 0, ((uint8_t *)&t121))) t129 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 32, ((uint8_t *)&t121))) t129 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 64, ((uint8_t *)&t121))) t129 = 1;
                            uint8_t t130 = (uint8_t)(t129);
                            if (!t130) {
                                goto gm_lb19;
                            }
                        }
                        {
                            void * t131 = gm_l0;
                            gm_b16_8 t132;
                            GM_ST(void *, (uint8_t *)&t132, (void *)(gm_so7em1q8clnib));
                            GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(7));
                            gm_f_parse_ident_n2c6b75((void *)&gm_l21, (void *)NULL, cx, NULL, t131, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t133 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (t133) {
                        } else {
                            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l21) + 8), 32);
                        }
                        {
                            void * t134 = gm_l0;
                            gm_tm4pc0emhrv1g t135;
                            gm_f_bump_q2i40re((void *)&t135, t134);
                        }
                        void * t136 = gm_l0;
                        gm_t9qkh0rsooc8d t137;
                        GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)30ULL));
                        uint8_t t138 = gm_f_at_kw_p0r3sr9(t136, t137);
                        if (t138) {
                            void * t139 = gm_l0;
                            gm_t08olq97rscn3 t140 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_t1s75i08qtptd t141;
                            GM_ST(uint8_t, (uint8_t *)&t141 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t141 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t141 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t141), t140);
                            ((uint8_t *)&t141)[32] = 1;
                            gm_f_parse_while_gvp1mcm((void *)&(*(gm_t2r7ck70p94ua *)gm_out), (void *)NULL, cx, NULL, t139, &t141);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        void * t142 = gm_l0;
                        gm_t9qkh0rsooc8d t143;
                        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)12ULL));
                        uint8_t t144 = gm_f_at_kw_p0r3sr9(t142, t143);
                        if (t144) {
                            {
                                void * t145 = gm_l0;
                                gm_t08olq97rscn3 t146 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                                gm_t1s75i08qtptd t147;
                                GM_ST(uint8_t, (uint8_t *)&t147 + 33, 0);
                                GM_ST(uint16_t, (uint8_t *)&t147 + 34, 0);
                                GM_ST(uint32_t, (uint8_t *)&t147 + 36, 0);
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t147), t146);
                                ((uint8_t *)&t147)[32] = 1;
                                gm_f_parse_for_q8vk3da((void *)&gm_l22, (void *)NULL, cx, NULL, t145, &t147);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t148 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                            if (t148) {
                            } else {
                                memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                                ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                void * t149 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l22) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tafvjh6cpln4f t150;
                                memset(&t150, 0, sizeof t150);
                                GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)2ULL));
                                GM_ST(void *, ((uint8_t *)&t150 + 8), t149);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t150);
                                goto gm_fdone;
                            }
                        }
                        {
                            void * t151 = gm_l0;
                            gm_t08olq97rscn3 t152 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_t1s75i08qtptd t153;
                            GM_ST(uint8_t, (uint8_t *)&t153 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t153 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t153 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t153), t152);
                            ((uint8_t *)&t153)[32] = 1;
                            gm_f_parse_with_hlmj8pt((void *)&gm_l23, (void *)NULL, cx, NULL, t151, &t153);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                        if (t154) {
                        } else {
                            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            void * t155 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l23) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tafvjh6cpln4f t156;
                            memset(&t156, 0, sizeof t156);
                            GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t156 + 8), t155);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t156);
                            goto gm_fdone;
                        }
                    }
gm_lb19:;
                }
gm_lb18:;
                goto gm_lb1;
            }
gm_lb17:;
            {
                goto gm_lb1;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 408, 5);
        }
gm_lb1:;
    }
    {
        void * t157 = gm_l0;
        uint8_t t158 = gm_f_binding_ahead_cjedtav(t157);
        if (t158) {
            gm_b16_8 t159 = gm_f_empty_slice_atlcs4j();
            void * t160 = gm_l0;
            gm_f_parse_binding_ojaae7v((void *)&gm_l24, (void *)NULL, cx, NULL, t160);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t161 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
            if (t161) {
            } else {
                memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tv2uf4leil5hq t162 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l24) + 8));
            gm_taiafe1jasg4m t163;
            GM_ST(gm_b16_8, ((uint8_t *)&t163 + 0), t159);
            GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t163 + 16), t162);
            gm_tafvjh6cpln4f t164;
            memset(&t164, 0, sizeof t164);
            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)0ULL));
            GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t164 + 8), t163);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t164);
            goto gm_fdone;
        }
        {
            {
                {
                    void * t165 = gm_l0;
                    gm_f_parse_pattern_binding_llafqnj((void *)&gm_l25, (void *)NULL, cx, NULL, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t166 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                if (t166) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l26), (((uint8_t *)&gm_l25) + 8), 128);
                }
                uint8_t t167 = (uint8_t)((((uint8_t *)&gm_l26))[120] != 0);
                if (!t167) {
                    goto gm_lb22;
                }
                {
                    memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l26), 120);
                }
                {
                    gm_tafvjh6cpln4f t168 = GM_LD(gm_tafvjh6cpln4f, ((uint8_t *)&F.l5));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t168);
                    goto gm_fdone;
                }
            }
gm_lb22:;
        }
gm_lb21:;
        void * t169 = gm_l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l27, (void *)NULL, cx, NULL, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t170 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
        if (t170) {
        } else {
            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l27) + 8), 96);
        {
            {
                {
                    void * t171 = gm_l0;
                    gm_t3fcbuehh3bs2 t172;
                    gm_f_kind_k239kpg((void *)&t172, t171);
                    gm_t6k157sild47t t173 = gm_f_assign_op_0s1u8tb(&t172);
                    gm_l28 = t173;
                }
                uint8_t t174 = (uint8_t)((((uint8_t *)&gm_l28))[3] != 0);
                if (!t174) {
                    goto gm_lb24;
                }
                gm_tjsp7bhdn2e8j t175 = GM_LD(gm_tjsp7bhdn2e8j, ((uint8_t *)&gm_l28));
                gm_l7 = t175;
                {
                    void * t176 = gm_l0;
                    gm_tm4pc0emhrv1g t177;
                    gm_f_bump_q2i40re((void *)&t177, t176);
                }
                {
                    void * t178 = gm_l0;
                    gm_f_parse_expr_bkb2n6e((void *)&gm_l29, (void *)NULL, cx, NULL, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t179 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                if (t179) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t180 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l29) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t180;
                }
                {
                    gm_trqfvmjtt4sij t181;
                    gm_f_list_vp1djv1((void *)&t181, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l9 = t181;
                }
                {
                    {
                        uint8_t t182 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 8) + 0));
                        uint8_t t183 = (uint8_t)(t182 == ((uint8_t)10ULL));
                        if (!t183) {
                            goto gm_lb26;
                        }
                        gm_b16_8 t184 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l6) + 8) + 8));
                        gm_l10 = t184;
                        gm_b16_8 t185 = gm_l10;
                        gm_l11 = t185;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t186 = gm_l12;
                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t188 = (t186 < t187);
                                if (!t188) {
                                    goto gm_lb27;
                                }
                                {
                                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t191 = gm_l12;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t189) + (uintptr_t)t191 * 144), 144);
                                            }
                                            {
                                                {
                                                    uint8_t t192 = (uint8_t)((((uint8_t *)&F.l13))[32] != 0);
                                                    if (t192) {
                                                        goto gm_lb33;
                                                    }
                                                    gm_l31 = ((uint8_t)0);
                                                    goto gm_lb32;
                                                }
gm_lb33:;
                                                {
                                                    gm_l31 = ((uint8_t)1);
                                                    goto gm_lb32;
                                                }
gm_lb34:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 445, 20);
                                            }
gm_lb32:;
                                            uint8_t t193 = gm_l31;
                                            if (t193) {
                                                gm_l30 = ((uint8_t)1);
                                            } else {
                                                uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 136));
                                                gm_l30 = t194;
                                            }
                                            uint8_t t195 = gm_l30;
                                            if (t195) {
                                                void * t196 = gm_l0;
                                                gm_tl874t2atnlh3 t197 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l13) + 40) + 80));
                                                gm_b16_8 t198;
                                                GM_ST(void *, (uint8_t *)&t198, (void *)(gm_sq5grn4267090));
                                                GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(62));
                                                gm_b0_1 t199 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t196, t197, t198);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                void * t200 = (void *)((uint8_t *)&F.l9);
                                                gm_b0_1 t201 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t200, &(*(gm_t5si4verbkncp *)(((uint8_t *)&F.l13) + 40)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb30;
                                        }
gm_lb31:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 444, 13);
                                    }
gm_lb30:;
                                }
gm_lb29:;
                                uint64_t t202 = gm_l12;
                                uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                                gm_l12 = t203;
                            }
                        }
gm_lb27:;
                        goto gm_lb25;
                    }
gm_lb26:;
                    void * t204 = (void *)((uint8_t *)&F.l9);
                    gm_b0_1 t205 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t204, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb25:;
                {
                    gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                    gm_tjsp7bhdn2e8j t207 = gm_l7;
                    void * t208 = gm_l8;
                    gm_t4d1qrgh0vnq1 t209;
                    GM_ST(uint8_t, (uint8_t *)&t209 + 19, 0);
                    GM_ST(uint32_t, (uint8_t *)&t209 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t206);
                    GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t209 + 16), t207);
                    GM_ST(void *, ((uint8_t *)&t209 + 24), t208);
                    gm_tafvjh6cpln4f t210;
                    memset(&t210, 0, sizeof t210);
                    GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t4d1qrgh0vnq1, ((uint8_t *)&t210 + 8), t209);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t210);
                    goto gm_fdone;
                }
            }
gm_lb24:;
        }
gm_lb23:;
    }
    {
        void * t211 = gm_l0;
        gm_t9qkh0rsooc8d t212;
        GM_ST(uint8_t, ((uint8_t *)&t212 + 0), ((uint8_t)55ULL));
        uint8_t t213 = gm_f_at_54906rm(t211, t212);
        if (t213) {
            gm_l32 = ((uint8_t)1);
        } else {
            void * t214 = gm_l0;
            gm_t9qkh0rsooc8d t215;
            GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)54ULL));
            uint8_t t216 = gm_f_at_54906rm(t214, t215);
            gm_l32 = t216;
        }
        uint8_t t217 = gm_l32;
        if (t217) {
            void * t218 = gm_l0;
            gm_tl874t2atnlh3 t219 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 80));
            gm_b16_8 t220;
            GM_ST(void *, (uint8_t *)&t220, (void *)(gm_st92e02eptd2q));
            GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(49));
            gm_b0_1 t221 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t218, t219, t220);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t222 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tafvjh6cpln4f t223;
        memset(&t223, 0, sizeof t223);
        GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t223 + 8), t222);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t223);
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
__attribute__((aligned(4))) void gm_f_parse_elem_kind_fblajg1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_elem_kind_fblajg1 F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* attrs */
    uint8_t gm_l2; /* is_err */
    gm_t08olq97rscn3 gm_l4; /* label */
    gm_tjsp7bhdn2e8j gm_l7; /* op */
    void * gm_l8; /* value */
    gm_b16_8 gm_l10; /* elems */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 4515u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t3fcbuehh3bs2 gm_l14;
    gm_tt7ek1a8bopcl gm_l15;
    gm_ta8qa3lgiolvh gm_l16;
    gm_toubi40nq8q34 gm_l17;
    gm_t5q7g12jsm3oo gm_l18;
    gm_toc4mrkn2e7o9 gm_l19;
    gm_t5asan7c3lidi gm_l20;
    gm_t4jn8fl3lmk5k gm_l21;
    gm_t5asan7c3lidi gm_l22;
    gm_t5asan7c3lidi gm_l23;
    gm_ta8qa3lgiolvh gm_l24;
    gm_tsb0jkvp3a17g gm_l25;
    gm_th4q2t8eg7knd gm_l26;
    gm_t5asan7c3lidi gm_l27;
    gm_t6k157sild47t gm_l28;
    gm_t5asan7c3lidi gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    {
        void * t36 = gm_l0;
        gm_f_kind_k239kpg((void *)&gm_l14, t36);
        {
            {
                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)2ULL));
                if (!t38) {
                    goto gm_lb2;
                }
                void * t39 = gm_l0;
                uint8_t t40 = gm_f_at_reported_kw_name_it872te(t39);
                if (!t40) {
                    goto gm_lb2;
                }
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)7ULL));
                if (!t42) {
                    goto gm_lb3;
                }
                void * t43 = gm_l0;
                uint8_t t44 = gm_f_attributed_binding_ahead_k9noef4(t43);
                if (t44) {
                    {
                        void * t45 = gm_l0;
                        gm_f_parse_attrs_imvfdlq_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t45);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t46 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                    if (t46) {
                    } else {
                        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                    gm_l1 = t47;
                    {
                        gm_b16_8 t48 = gm_l1;
                        void * t49 = gm_l0;
                        gm_f_parse_binding_ojaae7v_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t49);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t50 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                        if (t50) {
                        } else {
                            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        gm_tv2uf4leil5hq t51 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l16) + 8));
                        gm_taiafe1jasg4m t52;
                        GM_ST(gm_b16_8, ((uint8_t *)&t52 + 0), t48);
                        GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t52 + 16), t51);
                        gm_tafvjh6cpln4f t53;
                        memset(&t53, 0, sizeof t53);
                        GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t53 + 8), t52);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t53);
                        goto gm_fdone;
                    }
                }
                goto gm_lb1;
            }
gm_lb3:;
            {
                {
                    {
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t55 = (uint8_t)(t54 == ((uint8_t)2ULL));
                        if (!t55) {
                            goto gm_lb6;
                        }
                        uint8_t t56 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
                        if (!t57) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t59 = (uint8_t)(t58 == ((uint8_t)2ULL));
                        if (!t59) {
                            goto gm_lb7;
                        }
                        uint8_t t60 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t61 = (uint8_t)(t60 == ((uint8_t)8ULL));
                        if (!t61) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    goto gm_lb4;
                }
gm_lb5:;
                void * t62 = gm_l0;
                gm_t9qkh0rsooc8d t63;
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)8ULL));
                uint8_t t64 = gm_f_at_kw_p0r3sr9(t62, t63);
                gm_l2 = t64;
                {
                    void * t65 = gm_l0;
                    gm_tm4pc0emhrv1g t66;
                    gm_f_bump_q2i40re((void *)&t66, t65);
                }
                {
                    void * t67 = gm_l0;
                    gm_f_parse_elem_0jqgk59_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                if (t68) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l17) + 8), 144);
                }
                {
                    uint8_t t69 = gm_l2;
                    void * t70 = gm_f_new_0oj2e9g_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjnscs7ovli)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tgtub0v94d5u5 t71;
                    GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), t69);
                    GM_ST(void *, ((uint8_t *)&t71 + 8), t70);
                    gm_tafvjh6cpln4f t72;
                    memset(&t72, 0, sizeof t72);
                    GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)3ULL));
                    GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t72 + 8), t71);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t72);
                    goto gm_fdone;
                }
            }
gm_lb4:;
            {
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
                if (!t74) {
                    goto gm_lb8;
                }
                uint8_t t75 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t76 = (uint8_t)(t75 == ((uint8_t)29ULL));
                if (!t76) {
                    goto gm_lb8;
                }
                {
                    void * t77 = gm_l0;
                    gm_f_parse_when_stmt_a9ra0gh_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t77);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t78 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                if (t78) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t79 = gm_f_new_qlsqbft_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tt2g4r14evejs *)(((uint8_t *)&gm_l18) + 8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kqhkg2473ub)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tafvjh6cpln4f t80;
                    memset(&t80, 0, sizeof t80);
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)4ULL));
                    GM_ST(void *, ((uint8_t *)&t80 + 8), t79);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t80);
                    goto gm_fdone;
                }
            }
gm_lb8:;
            {
                uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t82 = (uint8_t)(t81 == ((uint8_t)2ULL));
                if (!t82) {
                    goto gm_lb9;
                }
                uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t84 = (uint8_t)(t83 == ((uint8_t)30ULL));
                if (!t84) {
                    goto gm_lb9;
                }
                {
                    void * t85 = gm_l0;
                    gm_t1s75i08qtptd t86;
                    memset(&t86, 0, sizeof t86);
                    gm_f_parse_while_gvp1mcm_sso7d0d((void *)&(*(gm_t2r7ck70p94ua *)gm_out), (void *)NULL, cx, NULL, t85, &t86);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_fdone;
                }
            }
gm_lb9:;
            {
                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t88 = (uint8_t)(t87 == ((uint8_t)8ULL));
                if (!t88) {
                    goto gm_lb10;
                }
                uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                uint8_t t90 = (uint8_t)(t89 == ((uint8_t)66ULL));
                if (!t90) {
                    goto gm_lb10;
                }
                {
                    void * t91 = gm_l0;
                    gm_f_parse_block_tpg3f1i_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t91);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t92 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                if (t92) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    gm_t79rbdv4rafe5 t93 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l19) + 8));
                    gm_tafvjh6cpln4f t94;
                    memset(&t94, 0, sizeof t94);
                    GM_ST(uint8_t, ((uint8_t *)&t94 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t94 + 8), t93);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t94);
                    goto gm_fdone;
                }
            }
gm_lb10:;
            {
                {
                    {
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                        if (!t96) {
                            goto gm_lb13;
                        }
                        uint8_t t97 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t98 = (uint8_t)(t97 == ((uint8_t)13ULL));
                        if (!t98) {
                            goto gm_lb13;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t100 = (uint8_t)(t99 == ((uint8_t)2ULL));
                        if (!t100) {
                            goto gm_lb14;
                        }
                        uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t102 = (uint8_t)(t101 == ((uint8_t)17ULL));
                        if (!t102) {
                            goto gm_lb14;
                        }
                        goto gm_lb12;
                    }
gm_lb14:;
                    {
                        uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                        if (!t104) {
                            goto gm_lb15;
                        }
                        uint8_t t105 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t106 = (uint8_t)(t105 == ((uint8_t)12ULL));
                        if (!t106) {
                            goto gm_lb15;
                        }
                        goto gm_lb12;
                    }
gm_lb15:;
                    {
                        uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                        uint8_t t108 = (uint8_t)(t107 == ((uint8_t)2ULL));
                        if (!t108) {
                            goto gm_lb16;
                        }
                        uint8_t t109 = GM_LD(uint8_t, ((((uint8_t *)&gm_l14) + 8) + 0));
                        uint8_t t110 = (uint8_t)(t109 == ((uint8_t)31ULL));
                        if (!t110) {
                            goto gm_lb16;
                        }
                        goto gm_lb12;
                    }
gm_lb16:;
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    void * t111 = gm_l0;
                    gm_f_parse_primary_1vvr4ji_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t111);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t112 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                if (t112) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t113 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l20) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tafvjh6cpln4f t114;
                    memset(&t114, 0, sizeof t114);
                    GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)2ULL));
                    GM_ST(void *, ((uint8_t *)&t114 + 8), t113);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t114);
                    goto gm_fdone;
                }
            }
gm_lb11:;
            {
                uint8_t t115 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
                uint8_t t116 = (uint8_t)(t115 == ((uint8_t)0ULL));
                if (!t116) {
                    goto gm_lb17;
                }
                {
                    {
                        void * t117 = gm_l0;
                        gm_t9qkh0rsooc8d t118;
                        GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)56ULL));
                        uint8_t t119 = gm_f_nth_is_3fgqmcb(t117, ((uint64_t)1ULL), t118);
                        if (!t119) {
                            goto gm_lb19;
                        }
                        {
                            void * t120 = gm_l0;
                            gm_t3fcbuehh3bs2 t121;
                            gm_f_nth_c0r2nvs((void *)&t121, t120, ((uint64_t)2ULL));
                            gm_t9qkh0rsooc8d t122;
                            GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)12ULL));
                            gm_t9qkh0rsooc8d t123;
                            GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)30ULL));
                            gm_t9qkh0rsooc8d t124;
                            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)31ULL));
                            gm_t3fcbuehh3bs2 t125;
                            GM_ST(uint8_t, (uint8_t *)&t125 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t125 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t125 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t125 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t125 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t125 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t125 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t125 + 8), t122);
                            gm_t3fcbuehh3bs2 t126;
                            GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t126 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t126 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t126 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t126 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t126 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t126 + 8), t123);
                            gm_t3fcbuehh3bs2 t127;
                            GM_ST(uint8_t, (uint8_t *)&t127 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t127 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t127 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t127 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t127 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t127 + 8), t124);
                            gm_t41cj6gvba3r8 t128;
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 0), t125);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 32), t126);
                            GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t128 + 64), t127);
                            uint8_t t129 = 0;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 0, ((uint8_t *)&t121))) t129 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 32, ((uint8_t *)&t121))) t129 = 1;
                            if (gm_eqt7ftn1841u(((uint8_t *)&t128) + 64, ((uint8_t *)&t121))) t129 = 1;
                            uint8_t t130 = (uint8_t)(t129);
                            if (!t130) {
                                goto gm_lb19;
                            }
                        }
                        {
                            void * t131 = gm_l0;
                            gm_b16_8 t132;
                            GM_ST(void *, (uint8_t *)&t132, (void *)(gm_so7em1q8clnib));
                            GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(7));
                            gm_f_parse_ident_n2c6b75_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t131, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t133 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                        if (t133) {
                        } else {
                            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&gm_l4), (((uint8_t *)&gm_l21) + 8), 32);
                        }
                        {
                            void * t134 = gm_l0;
                            gm_tm4pc0emhrv1g t135;
                            gm_f_bump_q2i40re((void *)&t135, t134);
                        }
                        void * t136 = gm_l0;
                        gm_t9qkh0rsooc8d t137;
                        GM_ST(uint8_t, ((uint8_t *)&t137 + 0), ((uint8_t)30ULL));
                        uint8_t t138 = gm_f_at_kw_p0r3sr9(t136, t137);
                        if (t138) {
                            void * t139 = gm_l0;
                            gm_t08olq97rscn3 t140 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_t1s75i08qtptd t141;
                            GM_ST(uint8_t, (uint8_t *)&t141 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t141 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t141 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t141), t140);
                            ((uint8_t *)&t141)[32] = 1;
                            gm_f_parse_while_gvp1mcm_sso7d0d((void *)&(*(gm_t2r7ck70p94ua *)gm_out), (void *)NULL, cx, NULL, t139, &t141);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_fdone;
                        }
                        void * t142 = gm_l0;
                        gm_t9qkh0rsooc8d t143;
                        GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)12ULL));
                        uint8_t t144 = gm_f_at_kw_p0r3sr9(t142, t143);
                        if (t144) {
                            {
                                void * t145 = gm_l0;
                                gm_t08olq97rscn3 t146 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                                gm_t1s75i08qtptd t147;
                                GM_ST(uint8_t, (uint8_t *)&t147 + 33, 0);
                                GM_ST(uint16_t, (uint8_t *)&t147 + 34, 0);
                                GM_ST(uint32_t, (uint8_t *)&t147 + 36, 0);
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t147), t146);
                                ((uint8_t *)&t147)[32] = 1;
                                gm_f_parse_for_q8vk3da_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t145, &t147);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t148 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                            if (t148) {
                            } else {
                                memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                                ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                void * t149 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l22) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tafvjh6cpln4f t150;
                                memset(&t150, 0, sizeof t150);
                                GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)2ULL));
                                GM_ST(void *, ((uint8_t *)&t150 + 8), t149);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t150);
                                goto gm_fdone;
                            }
                        }
                        {
                            void * t151 = gm_l0;
                            gm_t08olq97rscn3 t152 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l4));
                            gm_t1s75i08qtptd t153;
                            GM_ST(uint8_t, (uint8_t *)&t153 + 33, 0);
                            GM_ST(uint16_t, (uint8_t *)&t153 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t153 + 36, 0);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t153), t152);
                            ((uint8_t *)&t153)[32] = 1;
                            gm_f_parse_with_hlmj8pt_sso7d0d((void *)&gm_l23, (void *)NULL, cx, NULL, t151, &t153);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t154 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
                        if (t154) {
                        } else {
                            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        {
                            void * t155 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l23) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tafvjh6cpln4f t156;
                            memset(&t156, 0, sizeof t156);
                            GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t156 + 8), t155);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t156);
                            goto gm_fdone;
                        }
                    }
gm_lb19:;
                }
gm_lb18:;
                goto gm_lb1;
            }
gm_lb17:;
            {
                goto gm_lb1;
            }
gm_lb20:;
            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 408, 5);
        }
gm_lb1:;
    }
    {
        void * t157 = gm_l0;
        uint8_t t158 = gm_f_binding_ahead_cjedtav(t157);
        if (t158) {
            gm_b16_8 t159 = gm_f_empty_slice_atlcs4j();
            void * t160 = gm_l0;
            gm_f_parse_binding_ojaae7v_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t160);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t161 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
            if (t161) {
            } else {
                memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tv2uf4leil5hq t162 = GM_LD(gm_tv2uf4leil5hq, (((uint8_t *)&gm_l24) + 8));
            gm_taiafe1jasg4m t163;
            GM_ST(gm_b16_8, ((uint8_t *)&t163 + 0), t159);
            GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t163 + 16), t162);
            gm_tafvjh6cpln4f t164;
            memset(&t164, 0, sizeof t164);
            GM_ST(uint8_t, ((uint8_t *)&t164 + 0), ((uint8_t)0ULL));
            GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t164 + 8), t163);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t164);
            goto gm_fdone;
        }
        {
            {
                {
                    void * t165 = gm_l0;
                    gm_f_parse_pattern_binding_llafqnj_sso7d0d((void *)&gm_l25, (void *)NULL, cx, NULL, t165);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t166 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                if (t166) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    memmove(((uint8_t *)&gm_l26), (((uint8_t *)&gm_l25) + 8), 128);
                }
                uint8_t t167 = (uint8_t)((((uint8_t *)&gm_l26))[120] != 0);
                if (!t167) {
                    goto gm_lb22;
                }
                {
                    memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l26), 120);
                }
                {
                    gm_tafvjh6cpln4f t168 = GM_LD(gm_tafvjh6cpln4f, ((uint8_t *)&F.l5));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t168);
                    goto gm_fdone;
                }
            }
gm_lb22:;
        }
gm_lb21:;
        void * t169 = gm_l0;
        gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t170 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
        if (t170) {
        } else {
            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l27) + 8), 96);
        {
            {
                {
                    void * t171 = gm_l0;
                    gm_t3fcbuehh3bs2 t172;
                    gm_f_kind_k239kpg((void *)&t172, t171);
                    gm_t6k157sild47t t173 = gm_f_assign_op_0s1u8tb(&t172);
                    gm_l28 = t173;
                }
                uint8_t t174 = (uint8_t)((((uint8_t *)&gm_l28))[3] != 0);
                if (!t174) {
                    goto gm_lb24;
                }
                gm_tjsp7bhdn2e8j t175 = GM_LD(gm_tjsp7bhdn2e8j, ((uint8_t *)&gm_l28));
                gm_l7 = t175;
                {
                    void * t176 = gm_l0;
                    gm_tm4pc0emhrv1g t177;
                    gm_f_bump_q2i40re((void *)&t177, t176);
                }
                {
                    void * t178 = gm_l0;
                    gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l29, (void *)NULL, cx, NULL, t178);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t179 = (uint8_t)!((((uint8_t *)&gm_l29))[0] != 0);
                if (t179) {
                } else {
                    memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    void * t180 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l29) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l8 = t180;
                }
                {
                    gm_trqfvmjtt4sij t181;
                    gm_f_list_vp1djv1_sso7d0d((void *)&t181, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l9 = t181;
                }
                {
                    {
                        uint8_t t182 = GM_LD(uint8_t, ((((uint8_t *)&F.l6) + 8) + 0));
                        uint8_t t183 = (uint8_t)(t182 == ((uint8_t)10ULL));
                        if (!t183) {
                            goto gm_lb26;
                        }
                        gm_b16_8 t184 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l6) + 8) + 8));
                        gm_l10 = t184;
                        gm_b16_8 t185 = gm_l10;
                        gm_l11 = t185;
                        gm_l12 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t186 = gm_l12;
                                uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                uint8_t t188 = (t186 < t187);
                                if (!t188) {
                                    goto gm_lb27;
                                }
                                {
                                    void * t189 = GM_LD(void *, ((uint8_t *)&gm_l11));
                                    uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                                    uint64_t t191 = gm_l12;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t189) + (uintptr_t)t191 * 144), 144);
                                            }
                                            {
                                                {
                                                    uint8_t t192 = (uint8_t)((((uint8_t *)&F.l13))[32] != 0);
                                                    if (t192) {
                                                        goto gm_lb33;
                                                    }
                                                    gm_l31 = ((uint8_t)0);
                                                    goto gm_lb32;
                                                }
gm_lb33:;
                                                {
                                                    gm_l31 = ((uint8_t)1);
                                                    goto gm_lb32;
                                                }
gm_lb34:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 445, 20);
                                            }
gm_lb32:;
                                            uint8_t t193 = gm_l31;
                                            if (t193) {
                                                gm_l30 = ((uint8_t)1);
                                            } else {
                                                uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 136));
                                                gm_l30 = t194;
                                            }
                                            uint8_t t195 = gm_l30;
                                            if (t195) {
                                                void * t196 = gm_l0;
                                                gm_tl874t2atnlh3 t197 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l13) + 40) + 80));
                                                gm_b16_8 t198;
                                                GM_ST(void *, (uint8_t *)&t198, (void *)(gm_sq5grn4267090));
                                                GM_ST(uintptr_t, (uint8_t *)&t198 + 8, (uintptr_t)(62));
                                                gm_b0_1 t199 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t196, t197, t198);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                void * t200 = (void *)((uint8_t *)&F.l9);
                                                gm_b0_1 t201 = gm_f_push_d943vgp_sso7d0d((void *)NULL, cx, NULL, t200, &(*(gm_t5si4verbkncp *)(((uint8_t *)&F.l13) + 40)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb30;
                                        }
gm_lb31:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 444, 13);
                                    }
gm_lb30:;
                                }
gm_lb29:;
                                uint64_t t202 = gm_l12;
                                uint64_t t203 = (uint64_t)((uint64_t)t202 + (uint64_t)((uint64_t)1ULL));
                                gm_l12 = t203;
                            }
                        }
gm_lb27:;
                        goto gm_lb25;
                    }
gm_lb26:;
                    void * t204 = (void *)((uint8_t *)&F.l9);
                    gm_b0_1 t205 = gm_f_push_d943vgp_sso7d0d((void *)NULL, cx, NULL, t204, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l6)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb25:;
                {
                    gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                    gm_tjsp7bhdn2e8j t207 = gm_l7;
                    void * t208 = gm_l8;
                    gm_t4d1qrgh0vnq1 t209;
                    GM_ST(uint8_t, (uint8_t *)&t209 + 19, 0);
                    GM_ST(uint32_t, (uint8_t *)&t209 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t206);
                    GM_ST(gm_tjsp7bhdn2e8j, ((uint8_t *)&t209 + 16), t207);
                    GM_ST(void *, ((uint8_t *)&t209 + 24), t208);
                    gm_tafvjh6cpln4f t210;
                    memset(&t210, 0, sizeof t210);
                    GM_ST(uint8_t, ((uint8_t *)&t210 + 0), ((uint8_t)1ULL));
                    GM_ST(gm_t4d1qrgh0vnq1, ((uint8_t *)&t210 + 8), t209);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t210);
                    goto gm_fdone;
                }
            }
gm_lb24:;
        }
gm_lb23:;
    }
    {
        void * t211 = gm_l0;
        gm_t9qkh0rsooc8d t212;
        GM_ST(uint8_t, ((uint8_t *)&t212 + 0), ((uint8_t)55ULL));
        uint8_t t213 = gm_f_at_54906rm(t211, t212);
        if (t213) {
            gm_l32 = ((uint8_t)1);
        } else {
            void * t214 = gm_l0;
            gm_t9qkh0rsooc8d t215;
            GM_ST(uint8_t, ((uint8_t *)&t215 + 0), ((uint8_t)54ULL));
            uint8_t t216 = gm_f_at_54906rm(t214, t215);
            gm_l32 = t216;
        }
        uint8_t t217 = gm_l32;
        if (t217) {
            void * t218 = gm_l0;
            gm_tl874t2atnlh3 t219 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l6) + 80));
            gm_b16_8 t220;
            GM_ST(void *, (uint8_t *)&t220, (void *)(gm_st92e02eptd2q));
            GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(49));
            gm_b0_1 t221 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t218, t219, t220);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
            ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        void * t222 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tafvjh6cpln4f t223;
        memset(&t223, 0, sizeof t223);
        GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t223 + 8), t222);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t223);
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
inline __attribute__((aligned(4))) void gm_f_parse_for_q8vk3da(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_for_q8vk3da F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    void * gm_l5; /* iter */
    gm_tl874t2atnlh3 gm_l7; /* whole */
    GM_STACK_CHECK(&F, 1109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tdr614s65srq8 gm_l8;
    gm_tdr614s65srq8 gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_t5asan7c3lidi gm_l11;
    gm_toc4mrkn2e7o9 gm_l12;
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        void * t9 = gm_l0;
        uint32_t t10 = gm_f_lo_fp82gt4(t9);
        gm_l3 = t10;
    }
gm_lb1:;
    {
        void * t11 = gm_l0;
        gm_tm4pc0emhrv1g t12;
        gm_f_bump_q2i40re((void *)&t12, t11);
    }
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_jfj8aoh((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t13;
    }
    {
        void * t14 = (void *)((uint8_t *)&F.l4);
        void * t15 = gm_l0;
        gm_f_parse_pattern_mggn9o4((void *)&gm_l8, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t16) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t17 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t14, &(*(gm_tchftectkig9o *)(((uint8_t *)&gm_l8) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t18 = gm_l0;
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)57ULL));
            uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
            if (!t20) {
                goto gm_lb3;
            }
            {
                void * t21 = (void *)((uint8_t *)&F.l4);
                void * t22 = gm_l0;
                gm_f_parse_pattern_mggn9o4((void *)&gm_l9, (void *)NULL, cx, NULL, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t23) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t24 = gm_f_push_nnonkr8((void *)NULL, cx, NULL, t21, &(*(gm_tchftectkig9o *)(((uint8_t *)&gm_l9) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t25 = gm_l0;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_ssce05hnjd595));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(31));
    gm_t9qkh0rsooc8d t27;
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)15ULL));
    gm_t0u0j6voh3loe t28 = gm_f_expect_kw_7kbmp0i((void *)NULL, cx, NULL, t25, t27, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t28;
    uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t29) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
    {
        void * t31 = gm_l0;
        gm_f_parse_head_expr_6sofdhn((void *)&gm_l11, (void *)NULL, cx, NULL, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t32) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t33 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l11) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t33;
    }
    {
        void * t34 = gm_l0;
        gm_t1s75i08qtptd t35 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0((void *)&gm_l12, (void *)NULL, cx, NULL, t34, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t36) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l12) + 8), 40);
    }
    void * t37 = gm_l0;
    uint32_t t38 = gm_l3;
    gm_tl874t2atnlh3 t39 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t37, t38));
    gm_l7 = t39;
    {
        void * t40 = gm_l0;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t42 = gm_l5;
        gm_tl874t2atnlh3 t43 = gm_l7;
        gm_t1s75i08qtptd t44 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t45 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l6));
        gm_t0l6vh8eupt26 t46;
        GM_ST(uint32_t, (uint8_t *)&t46 + 116, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t46 + 0), t44);
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 40), t41);
        GM_ST(void *, ((uint8_t *)&t46 + 56), t42);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t46 + 64), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t46 + 104), t43);
        void * t47 = gm_f_new_5bcttcf((void *)NULL, cx, NULL, &t46, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kepdq5hb5it)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t48 = gm_l7;
        gm_tgred596vnmpr t49;
        memset(&t49, 0, sizeof t49);
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)42ULL));
        GM_ST(void *, ((uint8_t *)&t49 + 8), t47);
        gm_t5si4verbkncp t50;
        gm_f_mk_expr_53qj7nd((void *)&t50, t40, &t49, GM_CONV(gm_cseahvg8v7p0vs, t48));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t50);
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
inline __attribute__((aligned(4))) void gm_f_parse_for_q8vk3da_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_for_q8vk3da F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    void * gm_l5; /* iter */
    gm_tl874t2atnlh3 gm_l7; /* whole */
    GM_STACK_CHECK(&F, 1109u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tdr614s65srq8 gm_l8;
    gm_tdr614s65srq8 gm_l9;
    gm_t0u0j6voh3loe gm_l10;
    gm_t5asan7c3lidi gm_l11;
    gm_toc4mrkn2e7o9 gm_l12;
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        void * t9 = gm_l0;
        uint32_t t10 = gm_f_lo_fp82gt4(t9);
        gm_l3 = t10;
    }
gm_lb1:;
    {
        void * t11 = gm_l0;
        gm_tm4pc0emhrv1g t12;
        gm_f_bump_q2i40re((void *)&t12, t11);
    }
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_jfj8aoh_sso7d0d((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t13;
    }
    {
        void * t14 = (void *)((uint8_t *)&F.l4);
        void * t15 = gm_l0;
        gm_f_parse_pattern_mggn9o4_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t16 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t16) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_b0_1 t17 = gm_f_push_nnonkr8_sso7d0d((void *)NULL, cx, NULL, t14, &(*(gm_tchftectkig9o *)(((uint8_t *)&gm_l8) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t18 = gm_l0;
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)57ULL));
            uint8_t t20 = gm_f_eat_qmock9g(t18, t19);
            if (!t20) {
                goto gm_lb3;
            }
            {
                void * t21 = (void *)((uint8_t *)&F.l4);
                void * t22 = gm_l0;
                gm_f_parse_pattern_mggn9o4_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t22);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t23 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                if (t23) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_b0_1 t24 = gm_f_push_nnonkr8_sso7d0d((void *)NULL, cx, NULL, t21, &(*(gm_tchftectkig9o *)(((uint8_t *)&gm_l9) + 8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t25 = gm_l0;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_ssce05hnjd595));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(31));
    gm_t9qkh0rsooc8d t27;
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)15ULL));
    gm_t0u0j6voh3loe t28 = gm_f_expect_kw_7kbmp0i_sso7d0d((void *)NULL, cx, NULL, t25, t27, t26);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l10 = t28;
    uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t29) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t30 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l10) + 4));
    {
        void * t31 = gm_l0;
        gm_f_parse_head_expr_6sofdhn_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t32) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t33 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l11) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t33;
    }
    {
        void * t34 = gm_l0;
        gm_t1s75i08qtptd t35 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t34, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t36 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t36) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l6), (((uint8_t *)&gm_l12) + 8), 40);
    }
    void * t37 = gm_l0;
    uint32_t t38 = gm_l3;
    gm_tl874t2atnlh3 t39 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t37, t38));
    gm_l7 = t39;
    {
        void * t40 = gm_l0;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        void * t42 = gm_l5;
        gm_tl874t2atnlh3 t43 = gm_l7;
        gm_t1s75i08qtptd t44 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t45 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l6));
        gm_t0l6vh8eupt26 t46;
        GM_ST(uint32_t, (uint8_t *)&t46 + 116, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t46 + 0), t44);
        GM_ST(gm_b16_8, ((uint8_t *)&t46 + 40), t41);
        GM_ST(void *, ((uint8_t *)&t46 + 56), t42);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t46 + 64), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t46 + 104), t43);
        void * t47 = gm_f_new_5bcttcf_sso7d0d((void *)NULL, cx, NULL, &t46, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kepdq5hb5it)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t48 = gm_l7;
        gm_tgred596vnmpr t49;
        memset(&t49, 0, sizeof t49);
        GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)42ULL));
        GM_ST(void *, ((uint8_t *)&t49 + 8), t47);
        gm_t5si4verbkncp t50;
        gm_f_mk_expr_53qj7nd((void *)&t50, t40, &t49, GM_CONV(gm_cseahvg8v7p0vs, t48));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t50);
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
__attribute__((aligned(4))) void gm_f_parse_if_shktfou(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_if_shktfou F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_t08olq97rscn3 gm_l5; /* c2 */
    gm_t08olq97rscn3 gm_l6; /* name */
    gm_tl874t2atnlh3 gm_l7; /* whole */
    GM_STACK_CHECK(&F, 2409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tb74r8q5tp5pa gm_l9;
    gm_toc4mrkn2e7o9 gm_l10;
    uint8_t gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    gm_t5asan7c3lidi gm_l13;
    gm_t4jn8fl3lmk5k gm_l14;
    gm_toc4mrkn2e7o9 gm_l15;
    gm_t4jn8fl3lmk5k gm_l16;
    gm_t5asan7c3lidi gm_l17;
    gm_toc4mrkn2e7o9 gm_l18;
    gm_t5asan7c3lidi gm_l19;
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        void * t12 = gm_l0;
        gm_tm4pc0emhrv1g t13;
        gm_f_bump_q2i40re((void *)&t13, t12);
    }
    {
        void * t14 = gm_l0;
        gm_f_parse_cond_seq_p18qrb0((void *)&gm_l9, (void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l9) + 8), 48);
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_taqq58r((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l3);
        void * t18 = gm_l0;
        gm_t08olq97rscn3 t19 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l2) + 16));
        gm_f_parse_branch_cq0ln75((void *)&gm_l10, (void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t20) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t79rbdv4rafe5 t21 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l10) + 8));
        gm_tcuumjkg5eni6 t22;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t22 + 0), t19);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t22 + 32), t21);
        gm_b0_1 t23 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t17, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        for (;;) {
            void * t24 = gm_l0;
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)6ULL));
            uint8_t t26 = gm_f_at_kw_p0r3sr9(t24, t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = gm_l0;
                gm_t9qkh0rsooc8d t28;
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)13ULL));
                uint8_t t29 = gm_f_nth_is_kw_4i9ruj5(t27, ((uint64_t)1ULL), t28);
                if (t29) {
                    {
                        void * t30 = gm_l0;
                        gm_tm4pc0emhrv1g t31;
                        gm_f_bump_q2i40re((void *)&t31, t30);
                    }
                    void * t32 = gm_l0;
                    void * t33 = gm_l0;
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 72));
                    uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
                    if (o36) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 724, 42);
                    uint64_t t37 = r35;
                    gm_tf5srh4mp4b3i t38 = gm_f_cond_seq_last_semi_from_u5uv59c(t32, t37);
                    gm_l12 = t38;
                    {
                        {
                            uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                            if (t39) {
                                goto gm_lb5;
                            }
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 724, 16);
                    }
gm_lb4:;
                    uint8_t t40 = gm_l11;
                    if (t40) {
                        {
                            void * t41 = gm_l0;
                            void * t42 = gm_l0;
                            gm_f_parse_if_shktfou((void *)&gm_l13, (void *)NULL, cx, NULL, t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t43 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                            if (t43) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_t79rbdv4rafe5 t44;
                            gm_f_block_of_svjcjuv((void *)&t44, (void *)NULL, cx, NULL, t41, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l13) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ttja7ii61nila t45;
                            GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t45 + 8), t44);
                            GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                            GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t45);
                            ((uint8_t *)&F.l4)[48] = 1;
                        }
                        goto gm_lb1;
                    }
                    {
                        void * t46 = gm_l0;
                        gm_tm4pc0emhrv1g t47;
                        gm_f_bump_q2i40re((void *)&t47, t46);
                    }
                    {
                        void * t48 = gm_l0;
                        gm_f_parse_cond_6sk4htm((void *)&gm_l14, (void *)NULL, cx, NULL, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                    if (t49) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l14) + 8), 32);
                    }
                    {
                        void * t50 = (void *)((uint8_t *)&F.l3);
                        void * t51 = gm_l0;
                        gm_t08olq97rscn3 t52 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l5));
                        gm_f_parse_branch_cq0ln75((void *)&gm_l15, (void *)NULL, cx, NULL, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                        if (t53) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        gm_t79rbdv4rafe5 t54 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l15) + 8));
                        gm_tcuumjkg5eni6 t55;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t55 + 0), t52);
                        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t55 + 32), t54);
                        gm_b0_1 t56 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t50, &t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                } else {
                    {
                        {
                            void * t57 = gm_l0;
                            uint8_t t58 = gm_f_nth_is_name_oqhoobd(t57, ((uint64_t)1ULL));
                            if (!t58) {
                                goto gm_lb8;
                            }
                            void * t59 = gm_l0;
                            gm_t9qkh0rsooc8d t60;
                            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)60ULL));
                            uint8_t t61 = gm_f_nth_is_3fgqmcb(t59, ((uint64_t)2ULL), t60);
                            if (!t61) {
                                goto gm_lb8;
                            }
                            {
                                void * t62 = gm_l0;
                                gm_tm4pc0emhrv1g t63;
                                gm_f_bump_q2i40re((void *)&t63, t62);
                            }
                            {
                                void * t64 = gm_l0;
                                gm_b16_8 t65;
                                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s1pvh8pfrs3ir));
                                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(6));
                                gm_f_parse_name_figjvbe((void *)&gm_l16, (void *)NULL, cx, NULL, t64, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                            if (t66) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l16) + 8), 32);
                            }
                            {
                                void * t67 = gm_l0;
                                gm_tm4pc0emhrv1g t68;
                                gm_f_bump_q2i40re((void *)&t68, t67);
                            }
                            {
                                void * t69 = gm_l0;
                                gm_t08olq97rscn3 t70 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
                                gm_f_parse_body_ceee9qv((void *)&gm_l17, (void *)NULL, cx, NULL, t69);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t71 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                if (t71) {
                                } else {
                                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                    goto gm_fdone;
                                }
                                void * t72 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l17) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_ts686ckv8ehm2 t73;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t73 + 0), t70);
                                GM_ST(void *, ((uint8_t *)&t73 + 32), t72);
                                gm_ttja7ii61nila t74;
                                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_ts686ckv8ehm2, ((uint8_t *)&t74 + 8), t73);
                                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                                GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t74);
                                ((uint8_t *)&F.l4)[48] = 1;
                            }
                            goto gm_lb1;
                        }
gm_lb8:;
                        void * t75 = gm_l0;
                        gm_tm4pc0emhrv1g t76;
                        gm_f_bump_q2i40re((void *)&t76, t75);
                        void * t77 = gm_l0;
                        gm_t9qkh0rsooc8d t78;
                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)66ULL));
                        uint8_t t79 = gm_f_at_54906rm(t77, t78);
                        if (t79) {
                            {
                                void * t80 = gm_l0;
                                gm_f_parse_block_tpg3f1i((void *)&gm_l18, (void *)NULL, cx, NULL, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t81 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t81) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                gm_t79rbdv4rafe5 t82 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l18) + 8));
                                gm_ttja7ii61nila t83;
                                GM_ST(uint8_t, (uint8_t *)&t83 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t83 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t83 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t83 + 8), t82);
                                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                                GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t83);
                                ((uint8_t *)&F.l4)[48] = 1;
                            }
                        } else {
                            void * t84 = gm_l0;
                            void * t85 = gm_l0;
                            gm_f_parse_body_ceee9qv((void *)&gm_l19, (void *)NULL, cx, NULL, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                            if (t86) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_t79rbdv4rafe5 t87;
                            gm_f_block_of_svjcjuv((void *)&t87, (void *)NULL, cx, NULL, t84, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l19) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ttja7ii61nila t88;
                            GM_ST(uint8_t, (uint8_t *)&t88 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t88 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t88 + 8), t87);
                            GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                            GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t88);
                            ((uint8_t *)&F.l4)[48] = 1;
                        }
                        goto gm_lb1;
                    }
gm_lb7:;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t89 = gm_l0;
    uint32_t t90 = gm_l1;
    gm_tl874t2atnlh3 t91 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t89, t90));
    gm_l7 = t91;
    {
        void * t92 = gm_l0;
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t94 = gm_l7;
        gm_t9t5bnrf784qu t95 = GM_LD(gm_t9t5bnrf784qu, ((uint8_t *)&F.l4));
        gm_t99g4dkn8rrfb t96;
        GM_ST(uint32_t, (uint8_t *)&t96 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t93);
        GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t96 + 16), t95);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 72), t94);
        void * t97 = gm_f_new_ulodmu9((void *)NULL, cx, NULL, &t96, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kivb8gh6mgo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t98 = gm_l7;
        gm_tgred596vnmpr t99;
        memset(&t99, 0, sizeof t99);
        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)39ULL));
        GM_ST(void *, ((uint8_t *)&t99 + 8), t97);
        gm_f_mk_expr_53qj7nd((void *)&F.l8, t92, &t99, GM_CONV(gm_cseahvg8v7p0vs, t98));
    }
    {
        void * t100 = gm_l0;
        gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_t5si4verbkncp t102;
        gm_f_wrap_prefix_1ubklhi((void *)&t102, (void *)NULL, cx, NULL, t100, t101, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t102);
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
__attribute__((aligned(4))) void gm_f_parse_if_shktfou_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_if_shktfou F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    gm_t08olq97rscn3 gm_l5; /* c2 */
    gm_t08olq97rscn3 gm_l6; /* name */
    gm_tl874t2atnlh3 gm_l7; /* whole */
    GM_STACK_CHECK(&F, 2409u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tb74r8q5tp5pa gm_l9;
    gm_toc4mrkn2e7o9 gm_l10;
    uint8_t gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    gm_t5asan7c3lidi gm_l13;
    gm_t4jn8fl3lmk5k gm_l14;
    gm_toc4mrkn2e7o9 gm_l15;
    gm_t4jn8fl3lmk5k gm_l16;
    gm_t5asan7c3lidi gm_l17;
    gm_toc4mrkn2e7o9 gm_l18;
    gm_t5asan7c3lidi gm_l19;
    void * t10 = gm_l0;
    uint32_t t11 = gm_f_lo_fp82gt4(t10);
    gm_l1 = t11;
    {
        void * t12 = gm_l0;
        gm_tm4pc0emhrv1g t13;
        gm_f_bump_q2i40re((void *)&t13, t12);
    }
    {
        void * t14 = gm_l0;
        gm_f_parse_cond_seq_p18qrb0_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t15 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
    if (t15) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l9) + 8), 48);
    }
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_taqq58r_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l3);
        void * t18 = gm_l0;
        gm_t08olq97rscn3 t19 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l2) + 16));
        gm_f_parse_branch_cq0ln75_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t20 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
        if (t20) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        gm_t79rbdv4rafe5 t21 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l10) + 8));
        gm_tcuumjkg5eni6 t22;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t22 + 0), t19);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t22 + 32), t21);
        gm_b0_1 t23 = gm_f_push_0ie7e7i_sso7d0d((void *)NULL, cx, NULL, t17, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    {
        for (;;) {
            void * t24 = gm_l0;
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)6ULL));
            uint8_t t26 = gm_f_at_kw_p0r3sr9(t24, t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = gm_l0;
                gm_t9qkh0rsooc8d t28;
                GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)13ULL));
                uint8_t t29 = gm_f_nth_is_kw_4i9ruj5(t27, ((uint64_t)1ULL), t28);
                if (t29) {
                    {
                        void * t30 = gm_l0;
                        gm_tm4pc0emhrv1g t31;
                        gm_f_bump_q2i40re((void *)&t31, t30);
                    }
                    void * t32 = gm_l0;
                    void * t33 = gm_l0;
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 72));
                    uint64_t r35; bool o36 = __builtin_add_overflow(t34, ((uint64_t)1ULL), &r35);
                    if (o36) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 724, 42);
                    uint64_t t37 = r35;
                    gm_tf5srh4mp4b3i t38 = gm_f_cond_seq_last_semi_from_u5uv59c(t32, t37);
                    gm_l12 = t38;
                    {
                        {
                            uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                            if (t39) {
                                goto gm_lb5;
                            }
                            gm_l11 = ((uint8_t)0);
                            goto gm_lb4;
                        }
gm_lb5:;
                        {
                            gm_l11 = ((uint8_t)1);
                            goto gm_lb4;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 724, 16);
                    }
gm_lb4:;
                    uint8_t t40 = gm_l11;
                    if (t40) {
                        {
                            void * t41 = gm_l0;
                            void * t42 = gm_l0;
                            gm_f_parse_if_shktfou_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t42);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t43 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
                            if (t43) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_t79rbdv4rafe5 t44;
                            gm_f_block_of_svjcjuv_sso7d0d((void *)&t44, (void *)NULL, cx, NULL, t41, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l13) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ttja7ii61nila t45;
                            GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t45 + 8), t44);
                            GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                            GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t45);
                            ((uint8_t *)&F.l4)[48] = 1;
                        }
                        goto gm_lb1;
                    }
                    {
                        void * t46 = gm_l0;
                        gm_tm4pc0emhrv1g t47;
                        gm_f_bump_q2i40re((void *)&t47, t46);
                    }
                    {
                        void * t48 = gm_l0;
                        gm_f_parse_cond_6sk4htm_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                    if (t49) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)&gm_l14) + 8), 32);
                    }
                    {
                        void * t50 = (void *)((uint8_t *)&F.l3);
                        void * t51 = gm_l0;
                        gm_t08olq97rscn3 t52 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l5));
                        gm_f_parse_branch_cq0ln75_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t51);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t53 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                        if (t53) {
                        } else {
                            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                        gm_t79rbdv4rafe5 t54 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l15) + 8));
                        gm_tcuumjkg5eni6 t55;
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t55 + 0), t52);
                        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t55 + 32), t54);
                        gm_b0_1 t56 = gm_f_push_0ie7e7i_sso7d0d((void *)NULL, cx, NULL, t50, &t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                } else {
                    {
                        {
                            void * t57 = gm_l0;
                            uint8_t t58 = gm_f_nth_is_name_oqhoobd(t57, ((uint64_t)1ULL));
                            if (!t58) {
                                goto gm_lb8;
                            }
                            void * t59 = gm_l0;
                            gm_t9qkh0rsooc8d t60;
                            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)60ULL));
                            uint8_t t61 = gm_f_nth_is_3fgqmcb(t59, ((uint64_t)2ULL), t60);
                            if (!t61) {
                                goto gm_lb8;
                            }
                            {
                                void * t62 = gm_l0;
                                gm_tm4pc0emhrv1g t63;
                                gm_f_bump_q2i40re((void *)&t63, t62);
                            }
                            {
                                void * t64 = gm_l0;
                                gm_b16_8 t65;
                                GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s1pvh8pfrs3ir));
                                GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(6));
                                gm_f_parse_name_figjvbe_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t64, t65);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t66 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
                            if (t66) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                memmove(((uint8_t *)&gm_l6), (((uint8_t *)&gm_l16) + 8), 32);
                            }
                            {
                                void * t67 = gm_l0;
                                gm_tm4pc0emhrv1g t68;
                                gm_f_bump_q2i40re((void *)&t68, t67);
                            }
                            {
                                void * t69 = gm_l0;
                                gm_t08olq97rscn3 t70 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
                                gm_f_parse_body_ceee9qv_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t69);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t71 = (uint8_t)!((((uint8_t *)&gm_l17))[0] != 0);
                                if (t71) {
                                } else {
                                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                    goto gm_fdone;
                                }
                                void * t72 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l17) + 8)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_ts686ckv8ehm2 t73;
                                GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t73 + 0), t70);
                                GM_ST(void *, ((uint8_t *)&t73 + 32), t72);
                                gm_ttja7ii61nila t74;
                                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_ts686ckv8ehm2, ((uint8_t *)&t74 + 8), t73);
                                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                                GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t74);
                                ((uint8_t *)&F.l4)[48] = 1;
                            }
                            goto gm_lb1;
                        }
gm_lb8:;
                        void * t75 = gm_l0;
                        gm_tm4pc0emhrv1g t76;
                        gm_f_bump_q2i40re((void *)&t76, t75);
                        void * t77 = gm_l0;
                        gm_t9qkh0rsooc8d t78;
                        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)66ULL));
                        uint8_t t79 = gm_f_at_54906rm(t77, t78);
                        if (t79) {
                            {
                                void * t80 = gm_l0;
                                gm_f_parse_block_tpg3f1i_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t81 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                            if (t81) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                gm_t79rbdv4rafe5 t82 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l18) + 8));
                                gm_ttja7ii61nila t83;
                                GM_ST(uint8_t, (uint8_t *)&t83 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t83 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t83 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t83 + 8), t82);
                                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                                GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t83);
                                ((uint8_t *)&F.l4)[48] = 1;
                            }
                        } else {
                            void * t84 = gm_l0;
                            void * t85 = gm_l0;
                            gm_f_parse_body_ceee9qv_sso7d0d((void *)&gm_l19, (void *)NULL, cx, NULL, t85);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l19))[0] != 0);
                            if (t86) {
                            } else {
                                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_t79rbdv4rafe5 t87;
                            gm_f_block_of_svjcjuv_sso7d0d((void *)&t87, (void *)NULL, cx, NULL, t84, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l19) + 8)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ttja7ii61nila t88;
                            GM_ST(uint8_t, (uint8_t *)&t88 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t88 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t88 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t88 + 8), t87);
                            GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                            GM_ST(gm_ttja7ii61nila, ((uint8_t *)&F.l4), t88);
                            ((uint8_t *)&F.l4)[48] = 1;
                        }
                        goto gm_lb1;
                    }
gm_lb7:;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t89 = gm_l0;
    uint32_t t90 = gm_l1;
    gm_tl874t2atnlh3 t91 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t89, t90));
    gm_l7 = t91;
    {
        void * t92 = gm_l0;
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t94 = gm_l7;
        gm_t9t5bnrf784qu t95 = GM_LD(gm_t9t5bnrf784qu, ((uint8_t *)&F.l4));
        gm_t99g4dkn8rrfb t96;
        GM_ST(uint32_t, (uint8_t *)&t96 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t93);
        GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t96 + 16), t95);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 72), t94);
        void * t97 = gm_f_new_ulodmu9_sso7d0d((void *)NULL, cx, NULL, &t96, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kivb8gh6mgo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t98 = gm_l7;
        gm_tgred596vnmpr t99;
        memset(&t99, 0, sizeof t99);
        GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)39ULL));
        GM_ST(void *, ((uint8_t *)&t99 + 8), t97);
        gm_f_mk_expr_53qj7nd((void *)&F.l8, t92, &t99, GM_CONV(gm_cseahvg8v7p0vs, t98));
    }
    {
        void * t100 = gm_l0;
        gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_t5si4verbkncp t102;
        gm_f_wrap_prefix_1ubklhi_sso7d0d((void *)&t102, (void *)NULL, cx, NULL, t100, t101, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t102);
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
__attribute__((aligned(4))) void gm_f_parse_installs_opt_id008ej(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_installs_opt_id008ej F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* depth */
    uint8_t gm_l3; /* found */
    gm_t3fcbuehh3bs2 gm_l4; /* k */
    GM_STACK_CHECK(&F, 1152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t5asan7c3lidi gm_l12;
    gm_t0u0j6voh3loe gm_l13;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint8_t)0);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t11 = gm_l0;
                uint64_t t12 = gm_l1;
                gm_f_nth_c0r2nvs((void *)&gm_l4, t11, t12);
                uint64_t t13 = gm_l2;
                uint8_t t14 = (t13 > ((uint64_t)0ULL));
                if (t14) {
                    {
                        gm_t9qkh0rsooc8d t15;
                        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)62ULL));
                        gm_t3fcbuehh3bs2 t16 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&t16) + 0));
                        uint8_t t18 = (uint8_t)(t17 == ((uint8_t)8ULL));
                        if (t18) {
                            gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t16) + 8));
                            t18 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t19), ((uint8_t *)&t15));
                        }
                        uint8_t t20 = (uint8_t)(t18);
                        gm_t3fcbuehh3bs2 t21;
                        GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&t21 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t21 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 8), t15);
                        if (t20) {
                            gm_l6 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t22;
                            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)64ULL));
                            gm_t3fcbuehh3bs2 t23 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)8ULL));
                            if (t25) {
                                gm_t9qkh0rsooc8d t26 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t23) + 8));
                                t25 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t26), ((uint8_t *)&t22));
                            }
                            uint8_t t27 = (uint8_t)(t25);
                            gm_t3fcbuehh3bs2 t28;
                            GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t28 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t28 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t28 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t28 + 8), t22);
                            gm_l6 = t27;
                        }
                    }
                    uint8_t t29 = gm_l6;
                    if (t29) {
                        uint64_t t30 = gm_l2;
                        uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                        if (o32) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 250, 65);
                        uint64_t t33 = r31;
                        gm_l2 = t33;
                    }
                    {
                        gm_t9qkh0rsooc8d t34;
                        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)63ULL));
                        gm_t3fcbuehh3bs2 t35 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&t35) + 0));
                        uint8_t t37 = (uint8_t)(t36 == ((uint8_t)8ULL));
                        if (t37) {
                            gm_t9qkh0rsooc8d t38 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t35) + 8));
                            t37 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t38), ((uint8_t *)&t34));
                        }
                        uint8_t t39 = (uint8_t)(t37);
                        gm_t3fcbuehh3bs2 t40;
                        GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t40 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t40 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t40 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 8), t34);
                        if (t39) {
                            gm_l7 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t41;
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)65ULL));
                            gm_t3fcbuehh3bs2 t42 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&t42) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)8ULL));
                            if (t44) {
                                gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t42) + 8));
                                t44 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t45), ((uint8_t *)&t41));
                            }
                            uint8_t t46 = (uint8_t)(t44);
                            gm_t3fcbuehh3bs2 t47;
                            GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t47 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t47 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 8), t41);
                            gm_l7 = t46;
                        }
                    }
                    uint8_t t48 = gm_l7;
                    if (t48) {
                        uint64_t t49 = gm_l2;
                        uint64_t x52 = t49;
                        uint64_t r50 = (uint64_t)(x52 - ((uint64_t)1ULL)); bool o51 = r50 > x52;
                        if (o51) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 251, 65);
                        uint64_t t53 = r50;
                        gm_l2 = t53;
                    }
                    {
                        gm_t3fcbuehh3bs2 t54 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&t54) + 0));
                        uint8_t t56 = (uint8_t)((t55 == ((uint8_t)9ULL)));
                        gm_t3fcbuehh3bs2 t57;
                        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)9ULL));
                        if (t56) {
                            goto gm_lb1;
                        }
                    }
                } else {
                    gm_t9qkh0rsooc8d t58;
                    GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)56ULL));
                    gm_t3fcbuehh3bs2 t59 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&t59) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)8ULL));
                    if (t61) {
                        gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t59) + 8));
                        t61 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t62), ((uint8_t *)&t58));
                    }
                    uint8_t t63 = (uint8_t)(t61);
                    gm_t3fcbuehh3bs2 t64;
                    GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t64 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t64 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t64 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t64 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t64 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 8), t58);
                    if (t63) {
                        uint64_t t65 = gm_l1;
                        uint8_t t66 = (t65 > ((uint64_t)0ULL));
                        gm_l3 = t66;
                        goto gm_lb1;
                    } else {
                        {
                            gm_t9qkh0rsooc8d t67;
                            GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)62ULL));
                            gm_t3fcbuehh3bs2 t68 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&t68) + 0));
                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)8ULL));
                            if (t70) {
                                gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t68) + 8));
                                t70 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t71), ((uint8_t *)&t67));
                            }
                            uint8_t t72 = (uint8_t)(t70);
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
                            if (t72) {
                                gm_l8 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t74;
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)64ULL));
                                gm_t3fcbuehh3bs2 t75 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&t75) + 0));
                                uint8_t t77 = (uint8_t)(t76 == ((uint8_t)8ULL));
                                if (t77) {
                                    gm_t9qkh0rsooc8d t78 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t75) + 8));
                                    t77 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t78), ((uint8_t *)&t74));
                                }
                                uint8_t t79 = (uint8_t)(t77);
                                gm_t3fcbuehh3bs2 t80;
                                GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t80 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t80 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t80 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t80 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t80 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 8), t74);
                                gm_l8 = t79;
                            }
                        }
                        uint8_t t81 = gm_l8;
                        if (t81) {
                            gm_l2 = ((uint64_t)1ULL);
                        } else {
                            {
                                {
                                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)0ULL));
                                    if (!t83) {
                                        goto gm_lb5;
                                    }
                                    gm_l11 = ((uint8_t)1);
                                    goto gm_lb4;
                                }
gm_lb5:;
                                {
                                    gm_l11 = ((uint8_t)0);
                                    goto gm_lb4;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 258, 24);
                            }
gm_lb4:;
                            uint8_t t84 = gm_l11;
                            if (t84) {
                                gm_l10 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t85;
                                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)59ULL));
                                gm_t3fcbuehh3bs2 t86 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&t86) + 0));
                                uint8_t t88 = (uint8_t)(t87 == ((uint8_t)8ULL));
                                if (t88) {
                                    gm_t9qkh0rsooc8d t89 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t86) + 8));
                                    t88 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t89), ((uint8_t *)&t85));
                                }
                                uint8_t t90 = (uint8_t)(t88);
                                gm_t3fcbuehh3bs2 t91;
                                GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t91 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t91 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t91 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t91 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t91 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t91 + 8), t85);
                                gm_l10 = t90;
                            }
                            uint8_t t92 = gm_l10;
                            if (t92) {
                                gm_l9 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t93;
                                GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)0ULL));
                                gm_t3fcbuehh3bs2 t94 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&t94) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)8ULL));
                                if (t96) {
                                    gm_t9qkh0rsooc8d t97 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t94) + 8));
                                    t96 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t97), ((uint8_t *)&t93));
                                }
                                uint8_t t98 = (uint8_t)(t96);
                                gm_t3fcbuehh3bs2 t99;
                                GM_ST(uint8_t, (uint8_t *)&t99 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t99 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t99 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t99 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t99 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t99 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t99 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t99 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t99 + 8), t93);
                                gm_l9 = t98;
                            }
                            uint8_t t100 = gm_l9;
                            uint8_t t101 = (uint8_t)!t100;
                            if (t101) {
                                goto gm_lb1;
                            }
                        }
                    }
                }
                uint64_t t102 = gm_l1;
                uint64_t r103; bool o104 = __builtin_add_overflow(t102, ((uint64_t)1ULL), &r103);
                if (o104) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 261, 9);
                uint64_t t105 = r103;
                gm_l1 = t105;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t106 = gm_l3;
    uint8_t t107 = (uint8_t)!t106;
    if (t107) {
        gm_th2lqbo77pvsc t108;
        memset(&t108, 0, sizeof t108);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t108);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t109;
        gm_f_list_vp1djv1((void *)&t109, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t109;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb7;
            }
            {
                {
                    void * t110 = (void *)((uint8_t *)&F.l5);
                    void * t111 = gm_l0;
                    gm_toh0ootodhjue t112;
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)1));
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 1), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 2), ((uint8_t)0));
                    gm_f_parse_type_in_bvi7uav((void *)&gm_l12, (void *)NULL, cx, NULL, t111, t112);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t113 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                    if (t113) {
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t114 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t110, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l12) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t115 = gm_l0;
                gm_t9qkh0rsooc8d t116;
                GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)0ULL));
                uint8_t t117 = gm_f_eat_qmock9g(t115, t116);
                uint8_t t118 = (uint8_t)!t117;
                if (t118) {
                    goto gm_lb7;
                }
            }
gm_lb9:;
        }
    }
gm_lb7:;
    void * t119 = gm_l0;
    gm_b16_8 t120;
    GM_ST(void *, (uint8_t *)&t120, (void *)(gm_ssp6molhm7a6p));
    GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(37));
    gm_t9qkh0rsooc8d t121;
    GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)56ULL));
    gm_t0u0j6voh3loe t122 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t119, t121, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t122;
    uint8_t t123 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t123) {
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t124 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 4));
    {
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_th2lqbo77pvsc t126;
        GM_ST(uint8_t, (uint8_t *)&t126 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t126 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t126 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t126), t125);
        ((uint8_t *)&t126)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t126);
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
__attribute__((aligned(4))) void gm_f_parse_installs_opt_id008ej_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_installs_opt_id008ej F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* i */
    uint64_t gm_l2; /* depth */
    uint8_t gm_l3; /* found */
    gm_t3fcbuehh3bs2 gm_l4; /* k */
    GM_STACK_CHECK(&F, 1152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t5asan7c3lidi gm_l12;
    gm_t0u0j6voh3loe gm_l13;
    gm_l1 = ((uint64_t)0ULL);
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint8_t)0);
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t11 = gm_l0;
                uint64_t t12 = gm_l1;
                gm_f_nth_c0r2nvs((void *)&gm_l4, t11, t12);
                uint64_t t13 = gm_l2;
                uint8_t t14 = (t13 > ((uint64_t)0ULL));
                if (t14) {
                    {
                        gm_t9qkh0rsooc8d t15;
                        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)62ULL));
                        gm_t3fcbuehh3bs2 t16 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&t16) + 0));
                        uint8_t t18 = (uint8_t)(t17 == ((uint8_t)8ULL));
                        if (t18) {
                            gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t16) + 8));
                            t18 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t19), ((uint8_t *)&t15));
                        }
                        uint8_t t20 = (uint8_t)(t18);
                        gm_t3fcbuehh3bs2 t21;
                        GM_ST(uint8_t, (uint8_t *)&t21 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t21 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t21 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&t21 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t21 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21 + 8), t15);
                        if (t20) {
                            gm_l6 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t22;
                            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)64ULL));
                            gm_t3fcbuehh3bs2 t23 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)8ULL));
                            if (t25) {
                                gm_t9qkh0rsooc8d t26 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t23) + 8));
                                t25 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t26), ((uint8_t *)&t22));
                            }
                            uint8_t t27 = (uint8_t)(t25);
                            gm_t3fcbuehh3bs2 t28;
                            GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t28 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t28 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t28 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t28 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t28 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t28 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t28 + 8), t22);
                            gm_l6 = t27;
                        }
                    }
                    uint8_t t29 = gm_l6;
                    if (t29) {
                        uint64_t t30 = gm_l2;
                        uint64_t r31; bool o32 = __builtin_add_overflow(t30, ((uint64_t)1ULL), &r31);
                        if (o32) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 250, 65);
                        uint64_t t33 = r31;
                        gm_l2 = t33;
                    }
                    {
                        gm_t9qkh0rsooc8d t34;
                        GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)63ULL));
                        gm_t3fcbuehh3bs2 t35 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&t35) + 0));
                        uint8_t t37 = (uint8_t)(t36 == ((uint8_t)8ULL));
                        if (t37) {
                            gm_t9qkh0rsooc8d t38 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t35) + 8));
                            t37 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t38), ((uint8_t *)&t34));
                        }
                        uint8_t t39 = (uint8_t)(t37);
                        gm_t3fcbuehh3bs2 t40;
                        GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                        GM_ST(uint8_t, (uint8_t *)&t40 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t40 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t40 + 12, 0);
                        GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)8ULL));
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 8), t34);
                        if (t39) {
                            gm_l7 = ((uint8_t)1);
                        } else {
                            gm_t9qkh0rsooc8d t41;
                            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)65ULL));
                            gm_t3fcbuehh3bs2 t42 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&t42) + 0));
                            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)8ULL));
                            if (t44) {
                                gm_t9qkh0rsooc8d t45 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t42) + 8));
                                t44 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t45), ((uint8_t *)&t41));
                            }
                            uint8_t t46 = (uint8_t)(t44);
                            gm_t3fcbuehh3bs2 t47;
                            GM_ST(uint8_t, (uint8_t *)&t47 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 4, 0);
                            GM_ST(uint8_t, (uint8_t *)&t47 + 9, 0);
                            GM_ST(uint16_t, (uint8_t *)&t47 + 10, 0);
                            GM_ST(uint32_t, (uint8_t *)&t47 + 12, 0);
                            GM_ST(uint64_t, (uint8_t *)&t47 + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&t47 + 24, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t47 + 8), t41);
                            gm_l7 = t46;
                        }
                    }
                    uint8_t t48 = gm_l7;
                    if (t48) {
                        uint64_t t49 = gm_l2;
                        uint64_t x52 = t49;
                        uint64_t r50 = (uint64_t)(x52 - ((uint64_t)1ULL)); bool o51 = r50 > x52;
                        if (o51) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 251, 65);
                        uint64_t t53 = r50;
                        gm_l2 = t53;
                    }
                    {
                        gm_t3fcbuehh3bs2 t54 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                        uint8_t t55 = GM_LD(uint8_t, (((uint8_t *)&t54) + 0));
                        uint8_t t56 = (uint8_t)((t55 == ((uint8_t)9ULL)));
                        gm_t3fcbuehh3bs2 t57;
                        GM_ST(uint8_t, (uint8_t *)&t57 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t57 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t57 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&t57 + 24, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)9ULL));
                        if (t56) {
                            goto gm_lb1;
                        }
                    }
                } else {
                    gm_t9qkh0rsooc8d t58;
                    GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)56ULL));
                    gm_t3fcbuehh3bs2 t59 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&t59) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)8ULL));
                    if (t61) {
                        gm_t9qkh0rsooc8d t62 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t59) + 8));
                        t61 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t62), ((uint8_t *)&t58));
                    }
                    uint8_t t63 = (uint8_t)(t61);
                    gm_t3fcbuehh3bs2 t64;
                    GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t64 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t64 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t64 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t64 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t64 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 8), t58);
                    if (t63) {
                        uint64_t t65 = gm_l1;
                        uint8_t t66 = (t65 > ((uint64_t)0ULL));
                        gm_l3 = t66;
                        goto gm_lb1;
                    } else {
                        {
                            gm_t9qkh0rsooc8d t67;
                            GM_ST(uint8_t, ((uint8_t *)&t67 + 0), ((uint8_t)62ULL));
                            gm_t3fcbuehh3bs2 t68 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&t68) + 0));
                            uint8_t t70 = (uint8_t)(t69 == ((uint8_t)8ULL));
                            if (t70) {
                                gm_t9qkh0rsooc8d t71 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t68) + 8));
                                t70 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t71), ((uint8_t *)&t67));
                            }
                            uint8_t t72 = (uint8_t)(t70);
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
                            if (t72) {
                                gm_l8 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t74;
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)64ULL));
                                gm_t3fcbuehh3bs2 t75 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&t75) + 0));
                                uint8_t t77 = (uint8_t)(t76 == ((uint8_t)8ULL));
                                if (t77) {
                                    gm_t9qkh0rsooc8d t78 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t75) + 8));
                                    t77 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t78), ((uint8_t *)&t74));
                                }
                                uint8_t t79 = (uint8_t)(t77);
                                gm_t3fcbuehh3bs2 t80;
                                GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t80 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t80 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t80 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t80 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t80 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t80 + 8), t74);
                                gm_l8 = t79;
                            }
                        }
                        uint8_t t81 = gm_l8;
                        if (t81) {
                            gm_l2 = ((uint64_t)1ULL);
                        } else {
                            {
                                {
                                    uint8_t t82 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                                    uint8_t t83 = (uint8_t)(t82 == ((uint8_t)0ULL));
                                    if (!t83) {
                                        goto gm_lb5;
                                    }
                                    gm_l11 = ((uint8_t)1);
                                    goto gm_lb4;
                                }
gm_lb5:;
                                {
                                    gm_l11 = ((uint8_t)0);
                                    goto gm_lb4;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 258, 24);
                            }
gm_lb4:;
                            uint8_t t84 = gm_l11;
                            if (t84) {
                                gm_l10 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t85;
                                GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)59ULL));
                                gm_t3fcbuehh3bs2 t86 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&t86) + 0));
                                uint8_t t88 = (uint8_t)(t87 == ((uint8_t)8ULL));
                                if (t88) {
                                    gm_t9qkh0rsooc8d t89 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t86) + 8));
                                    t88 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t89), ((uint8_t *)&t85));
                                }
                                uint8_t t90 = (uint8_t)(t88);
                                gm_t3fcbuehh3bs2 t91;
                                GM_ST(uint8_t, (uint8_t *)&t91 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t91 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t91 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t91 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t91 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t91 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t91 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t91 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t91 + 8), t85);
                                gm_l10 = t90;
                            }
                            uint8_t t92 = gm_l10;
                            if (t92) {
                                gm_l9 = ((uint8_t)1);
                            } else {
                                gm_t9qkh0rsooc8d t93;
                                GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)0ULL));
                                gm_t3fcbuehh3bs2 t94 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l4));
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&t94) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)8ULL));
                                if (t96) {
                                    gm_t9qkh0rsooc8d t97 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t94) + 8));
                                    t96 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t97), ((uint8_t *)&t93));
                                }
                                uint8_t t98 = (uint8_t)(t96);
                                gm_t3fcbuehh3bs2 t99;
                                GM_ST(uint8_t, (uint8_t *)&t99 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t99 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t99 + 4, 0);
                                GM_ST(uint8_t, (uint8_t *)&t99 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t99 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t99 + 12, 0);
                                GM_ST(uint64_t, (uint8_t *)&t99 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t99 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t99 + 8), t93);
                                gm_l9 = t98;
                            }
                            uint8_t t100 = gm_l9;
                            uint8_t t101 = (uint8_t)!t100;
                            if (t101) {
                                goto gm_lb1;
                            }
                        }
                    }
                }
                uint64_t t102 = gm_l1;
                uint64_t r103; bool o104 = __builtin_add_overflow(t102, ((uint64_t)1ULL), &r103);
                if (o104) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 261, 9);
                uint64_t t105 = r103;
                gm_l1 = t105;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint8_t t106 = gm_l3;
    uint8_t t107 = (uint8_t)!t106;
    if (t107) {
        gm_th2lqbo77pvsc t108;
        memset(&t108, 0, sizeof t108);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t108);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t109;
        gm_f_list_vp1djv1_sso7d0d((void *)&t109, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t109;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb7;
            }
            {
                {
                    void * t110 = (void *)((uint8_t *)&F.l5);
                    void * t111 = gm_l0;
                    gm_toh0ootodhjue t112;
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)1));
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 1), ((uint8_t)0));
                    GM_ST(uint8_t, ((uint8_t *)&t112 + 2), ((uint8_t)0));
                    gm_f_parse_type_in_bvi7uav_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t111, t112);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t113 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                    if (t113) {
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t114 = gm_f_push_d943vgp_sso7d0d((void *)NULL, cx, NULL, t110, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l12) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t115 = gm_l0;
                gm_t9qkh0rsooc8d t116;
                GM_ST(uint8_t, ((uint8_t *)&t116 + 0), ((uint8_t)0ULL));
                uint8_t t117 = gm_f_eat_qmock9g(t115, t116);
                uint8_t t118 = (uint8_t)!t117;
                if (t118) {
                    goto gm_lb7;
                }
            }
gm_lb9:;
        }
    }
gm_lb7:;
    void * t119 = gm_l0;
    gm_b16_8 t120;
    GM_ST(void *, (uint8_t *)&t120, (void *)(gm_ssp6molhm7a6p));
    GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(37));
    gm_t9qkh0rsooc8d t121;
    GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)56ULL));
    gm_t0u0j6voh3loe t122 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t119, t121, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l13 = t122;
    uint8_t t123 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t123) {
    } else {
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t124 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l13) + 4));
    {
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_th2lqbo77pvsc t126;
        GM_ST(uint8_t, (uint8_t *)&t126 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t126 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t126 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t126), t125);
        ((uint8_t *)&t126)[16] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out))[0] = 0;
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_thk954m1ol1ig *)gm_out) + 8), t126);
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
inline __attribute__((aligned(4))) void gm_f_parse_labeled_block_s1cpmi0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_labeled_block_s1cpmi0 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    GM_STACK_CHECK(&F, 420u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toc4mrkn2e7o9 gm_l3;
    uint8_t gm_l4;
    gm_t5asan7c3lidi gm_l5;
    {
        {
            {
                uint8_t t9 = (uint8_t)((((uint8_t *)a1))[32] != 0);
                if (!t9) {
                    goto gm_lb3;
                }
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)a1), 32);
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 88);
                gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                gm_b0_1 t13 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t11, t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        void * t14 = gm_l0;
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)60ULL));
        uint8_t t16 = gm_f_eat_qmock9g(t14, t15);
        if (t16) {
            void * t17 = gm_l0;
            void * t18 = gm_l0;
            gm_f_parse_body_ceee9qv((void *)&gm_l5, (void *)NULL, cx, NULL, t18);
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (t19) {
            } else {
                memset(&F.ret, 0, sizeof F.ret);
                ((uint8_t *)&F.ret)[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                goto gm_ld8_1;
            }
            gm_t79rbdv4rafe5 t20;
            gm_f_block_of_svjcjuv((void *)&t20, (void *)NULL, cx, NULL, t17, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&F.ret + 8), t20);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld8_1;
        }
        void * t21 = gm_l0;
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)66ULL));
        uint8_t t23 = gm_f_at_54906rm(t21, t22);
        uint8_t t24 = (uint8_t)!t23;
        if (t24) {
            void * t25 = gm_l0;
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sat5jmu7f8npq));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(29));
            gm_b0_1 t27 = gm_f_expected_5famfb9((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld8_1;
        }
        void * t28 = gm_l0;
        gm_f_parse_block_tpg3f1i((void *)&gm_l3, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_ld8_1;
        }
    }
    {
        {
            {
                uint8_t t33 = (uint8_t)((((uint8_t *)a1))[32] != 0);
                if (t33) {
                    goto gm_lb31;
                }
                gm_l4 = ((uint8_t)0);
                goto gm_lb30;
            }
gm_lb31:;
            {
                gm_l4 = ((uint8_t)1);
                goto gm_lb30;
            }
gm_lb32:;
            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 198, 14);
        }
gm_lb30:;
        uint8_t t34 = gm_l4;
        if (t34) {
            void * t35 = gm_l0;
            void * t36 = (void *)(((uint8_t *)t35) + 88);
            gm_th2lqbo77pvsc t37;
            gm_f_pop_vr08sii((void *)&t37, t36);
        }
    }
    goto gm_ls38;
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            {
                uint8_t t43 = (uint8_t)((((uint8_t *)a1))[32] != 0);
                if (t43) {
                    goto gm_lb41;
                }
                gm_l4 = ((uint8_t)0);
                goto gm_lb40;
            }
gm_lb41:;
            {
                gm_l4 = ((uint8_t)1);
                goto gm_lb40;
            }
gm_lb42:;
            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 198, 14);
        }
gm_lb40:;
        uint8_t t44 = gm_l4;
        if (t44) {
            void * t45 = gm_l0;
            void * t46 = (void *)(((uint8_t *)t45) + 88);
            gm_th2lqbo77pvsc t47;
            gm_f_pop_vr08sii((void *)&t47, t46);
        }
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls38:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l3), 48);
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
inline __attribute__((aligned(4))) void gm_f_parse_labeled_block_s1cpmi0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_labeled_block_s1cpmi0 F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    GM_STACK_CHECK(&F, 420u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toc4mrkn2e7o9 gm_l3;
    uint8_t gm_l4;
    gm_t5asan7c3lidi gm_l5;
    {
        {
            {
                uint8_t t9 = (uint8_t)((((uint8_t *)a1))[32] != 0);
                if (!t9) {
                    goto gm_lb3;
                }
                memmove(((uint8_t *)&gm_l2), ((uint8_t *)a1), 32);
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 88);
                gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                gm_b0_1 t13 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t11, t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        void * t14 = gm_l0;
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)60ULL));
        uint8_t t16 = gm_f_eat_qmock9g(t14, t15);
        if (t16) {
            void * t17 = gm_l0;
            void * t18 = gm_l0;
            gm_f_parse_body_ceee9qv_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t18);
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            uint8_t t19 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (t19) {
            } else {
                memset(&F.ret, 0, sizeof F.ret);
                ((uint8_t *)&F.ret)[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                goto gm_ld8_1;
            }
            gm_t79rbdv4rafe5 t20;
            gm_f_block_of_svjcjuv_sso7d0d((void *)&t20, (void *)NULL, cx, NULL, t17, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            GM_ST(uint8_t, (uint8_t *)&F.ret + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&F.ret + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&F.ret + 4, 0);
            ((uint8_t *)&F.ret)[0] = 0;
            GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&F.ret + 8), t20);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld8_1;
        }
        void * t21 = gm_l0;
        gm_t9qkh0rsooc8d t22;
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)66ULL));
        uint8_t t23 = gm_f_at_54906rm(t21, t22);
        uint8_t t24 = (uint8_t)!t23;
        if (t24) {
            void * t25 = gm_l0;
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sat5jmu7f8npq));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(29));
            gm_b0_1 t27 = gm_f_expected_5famfb9_sso7d0d((void *)NULL, cx, NULL, t25, t26);
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            memset(&F.ret, 0, sizeof F.ret);
            ((uint8_t *)&F.ret)[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&F.ret + 8), GM_ZERO(gm_b0_1));
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
            goto gm_ld8_1;
        }
        void * t28 = gm_l0;
        gm_f_parse_block_tpg3f1i_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_ld8_1;
        }
    }
    {
        {
            {
                uint8_t t33 = (uint8_t)((((uint8_t *)a1))[32] != 0);
                if (t33) {
                    goto gm_lb31;
                }
                gm_l4 = ((uint8_t)0);
                goto gm_lb30;
            }
gm_lb31:;
            {
                gm_l4 = ((uint8_t)1);
                goto gm_lb30;
            }
gm_lb32:;
            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 198, 14);
        }
gm_lb30:;
        uint8_t t34 = gm_l4;
        if (t34) {
            void * t35 = gm_l0;
            void * t36 = (void *)(((uint8_t *)t35) + 88);
            gm_th2lqbo77pvsc t37;
            gm_f_pop_vr08sii((void *)&t37, t36);
        }
    }
    goto gm_ls38;
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            {
                uint8_t t43 = (uint8_t)((((uint8_t *)a1))[32] != 0);
                if (t43) {
                    goto gm_lb41;
                }
                gm_l4 = ((uint8_t)0);
                goto gm_lb40;
            }
gm_lb41:;
            {
                gm_l4 = ((uint8_t)1);
                goto gm_lb40;
            }
gm_lb42:;
            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 198, 14);
        }
gm_lb40:;
        uint8_t t44 = gm_l4;
        if (t44) {
            void * t45 = gm_l0;
            void * t46 = (void *)(((uint8_t *)t45) + 88);
            gm_th2lqbo77pvsc t47;
            gm_f_pop_vr08sii((void *)&t47, t46);
        }
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls38:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l3), 48);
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
inline __attribute__((aligned(4))) void gm_f_parse_let_else_e2n01r7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_parse_let_else_e2n01r7 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 632u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t5asan7c3lidi gm_l4;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = gm_f_nth_is_name_oqhoobd(t6, ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            gm_t9qkh0rsooc8d t9;
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)60ULL));
            uint8_t t10 = gm_f_nth_is_3fgqmcb(t8, ((uint64_t)1ULL), t9);
            if (!t10) {
                goto gm_lb2;
            }
            void * t11 = gm_l0;
            void * t12 = gm_l0;
            gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t12));
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sitbu884cbr46));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(95));
            gm_b0_1 t15 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t11, t13, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t16 = gm_l0;
                gm_tm4pc0emhrv1g t17;
                gm_f_bump_q2i40re((void *)&t17, t16);
            }
            {
                void * t18 = gm_l0;
                gm_tm4pc0emhrv1g t19;
                gm_f_bump_q2i40re((void *)&t19, t18);
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t20 = gm_l0;
        gm_f_parse_body_ceee9qv((void *)&gm_l4, (void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t21) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 8), 96);
    }
    {
        gm_tchftectkig9o t22 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
        void * t23 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_te9h6095edflt t25;
        GM_ST(gm_tchftectkig9o, ((uint8_t *)&t25 + 0), t22);
        GM_ST(void *, ((uint8_t *)&t25 + 64), t23);
        GM_ST(void *, ((uint8_t *)&t25 + 72), t24);
        gm_tafvjh6cpln4f t26;
        memset(&t26, 0, sizeof t26);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)7ULL));
        GM_ST(gm_te9h6095edflt, ((uint8_t *)&t26 + 8), t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t26);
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
inline __attribute__((aligned(4))) void gm_f_parse_let_else_e2n01r7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2) {
    struct gm_fr_parse_let_else_e2n01r7 F;
    void * gm_l0; /* p */
    GM_STACK_CHECK(&F, 632u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t5asan7c3lidi gm_l4;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        {
            void * t6 = gm_l0;
            uint8_t t7 = gm_f_nth_is_name_oqhoobd(t6, ((uint64_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = gm_l0;
            gm_t9qkh0rsooc8d t9;
            GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)60ULL));
            uint8_t t10 = gm_f_nth_is_3fgqmcb(t8, ((uint64_t)1ULL), t9);
            if (!t10) {
                goto gm_lb2;
            }
            void * t11 = gm_l0;
            void * t12 = gm_l0;
            gm_tl874t2atnlh3 t13 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t12));
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sitbu884cbr46));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(95));
            gm_b0_1 t15 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t11, t13, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t16 = gm_l0;
                gm_tm4pc0emhrv1g t17;
                gm_f_bump_q2i40re((void *)&t17, t16);
            }
            {
                void * t18 = gm_l0;
                gm_tm4pc0emhrv1g t19;
                gm_f_bump_q2i40re((void *)&t19, t18);
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t20 = gm_l0;
        gm_f_parse_body_ceee9qv_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t21) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l4) + 8), 96);
    }
    {
        gm_tchftectkig9o t22 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
        void * t23 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_te9h6095edflt t25;
        GM_ST(gm_tchftectkig9o, ((uint8_t *)&t25 + 0), t22);
        GM_ST(void *, ((uint8_t *)&t25 + 64), t23);
        GM_ST(void *, ((uint8_t *)&t25 + 72), t24);
        gm_tafvjh6cpln4f t26;
        memset(&t26, 0, sizeof t26);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)7ULL));
        GM_ST(gm_te9h6095edflt, ((uint8_t *)&t26 + 8), t25);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t26);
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
inline __attribute__((aligned(4))) void gm_f_parse_match_1lcgsrh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_match_1lcgsrh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* scrutinee */
    gm_b16_8 gm_l3; /* arms */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    gm_t9qkh0rsooc8d gm_l7;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_head_expr_6sofdhn((void *)&gm_l5, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t8 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sd48v0fh5kl37));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(23));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t12 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t9, t11, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t12;
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t13) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
    void * t15 = gm_l0;
    gm_t9qkh0rsooc8d t16 = gm_f_enter_5bf793b((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t16;
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t18 = gm_l0;
    gm_b16_8 t19 = gm_f_parse_arms_24fl9da((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t19;
    void * t20 = gm_l0;
    gm_f_leave_rb20u32(t20);
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t21, t22));
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b16_8 t26 = gm_l3;
        gm_tl874t2atnlh3 t27 = gm_l4;
        gm_tiacef8jroje2 t28;
        GM_ST(uint32_t, (uint8_t *)&t28 + 36, 0);
        GM_ST(void *, ((uint8_t *)&t28 + 0), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 8), t26);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t28 + 24), t27);
        void * t29 = gm_f_new_lrokjci((void *)NULL, cx, NULL, &t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kcste4ph7lc)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tgred596vnmpr t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)40ULL));
        GM_ST(void *, ((uint8_t *)&t31 + 8), t29);
        gm_t5si4verbkncp t32;
        gm_f_mk_expr_53qj7nd((void *)&t32, t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t32);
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
inline __attribute__((aligned(4))) void gm_f_parse_match_1lcgsrh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_match_1lcgsrh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* scrutinee */
    gm_b16_8 gm_l3; /* arms */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 646u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_t0u0j6voh3loe gm_l6;
    gm_t9qkh0rsooc8d gm_l7;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_head_expr_6sofdhn_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t8 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    void * t9 = gm_l0;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sd48v0fh5kl37));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(23));
    gm_t9qkh0rsooc8d t11;
    GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)66ULL));
    gm_t0u0j6voh3loe t12 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t9, t11, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t12;
    uint8_t t13 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t13) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l6) + 4));
    void * t15 = gm_l0;
    gm_t9qkh0rsooc8d t16 = gm_f_enter_5bf793b_sso7d0d((void *)NULL, cx, NULL, t15);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t16;
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    void * t18 = gm_l0;
    gm_b16_8 t19 = gm_f_parse_arms_24fl9da_sso7d0d((void *)NULL, cx, NULL, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t19;
    void * t20 = gm_l0;
    gm_f_leave_rb20u32(t20);
    void * t21 = gm_l0;
    uint32_t t22 = gm_l1;
    gm_tl874t2atnlh3 t23 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t21, t22));
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l2;
        gm_b16_8 t26 = gm_l3;
        gm_tl874t2atnlh3 t27 = gm_l4;
        gm_tiacef8jroje2 t28;
        GM_ST(uint32_t, (uint8_t *)&t28 + 36, 0);
        GM_ST(void *, ((uint8_t *)&t28 + 0), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 8), t26);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t28 + 24), t27);
        void * t29 = gm_f_new_lrokjci_sso7d0d((void *)NULL, cx, NULL, &t28, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kcste4ph7lc)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tgred596vnmpr t31;
        memset(&t31, 0, sizeof t31);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)40ULL));
        GM_ST(void *, ((uint8_t *)&t31 + 8), t29);
        gm_t5si4verbkncp t32;
        gm_f_mk_expr_53qj7nd((void *)&t32, t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t32);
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
__attribute__((aligned(4))) void gm_f_parse_pattern_binding_llafqnj(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_pattern_binding_llafqnj F;
    uint32_t gm_l2; /* start */
    gm_tl874t2atnlh3 gm_l4; /* op */
    void * gm_l5; /* ty */
    uint8_t gm_l6; /* is_const */
    gm_b16_8 gm_l9; /* names */
    gm_t9qkh0rsooc8d gm_l10; /* kind */
    GM_STACK_CHECK(&F, 4260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tvsta7bc9agmp gm_l12;
    gm_t5asan7c3lidi gm_l13;
    gm_t2r7ck70p94ua gm_l14;
    gm_t5asan7c3lidi gm_l15;
    gm_t0u0j6voh3loe gm_l16;
    gm_tm4pc0emhrv1g gm_l17;
    gm_t5asan7c3lidi gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_t2r7ck70p94ua gm_l22;
    gm_t2r7ck70p94ua gm_l23;
    gm_th2lqbo77pvsc gm_l24;
    gm_t9qkh0rsooc8d gm_l25;
    void * t12 = F.l0;
    uint8_t t13 = gm_f_pattern_binds_ahead_o32bumc(t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_th4q2t8eg7knd t15;
        memset(&t15, 0, sizeof t15);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
        GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    {
        void * t16 = F.l0;
        gm_closure t17 = ((gm_closure){(void *)gm_f_fn_ea33ol4, (void *)&F.h, cx});
        gm_f_speculate_j6q99ri((void *)&gm_l12, (void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l12))[64] != 0);
    if (t18) {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l12), 64);
    } else {
        gm_th4q2t8eg7knd t19;
        memset(&t19, 0, sizeof t19);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
        GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    uint32_t t20 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 48) + 4));
    gm_l2 = t20;
    void * t21 = F.l0;
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)22ULL));
    uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
    if (t23) {
        {
            void * t24 = F.l0;
            gm_f_parse_expr_bkb2n6e((void *)&gm_l13, (void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
        if (t25) {
        } else {
            memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
            ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l13) + 8), 96);
        }
        void * t26 = F.l0;
        gm_t9qkh0rsooc8d t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)6ULL));
        uint8_t t28 = gm_f_at_kw_p0r3sr9(t26, t27);
        if (t28) {
            {
                void * t29 = F.l0;
                gm_tchftectkig9o t30 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
                gm_t5si4verbkncp t31 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
                gm_f_parse_let_else_e2n01r7((void *)&gm_l14, (void *)NULL, cx, NULL, t29, &t30, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t32) {
            } else {
                memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_tafvjh6cpln4f t33 = GM_LD(gm_tafvjh6cpln4f, (((uint8_t *)&gm_l14) + 8));
                gm_th4q2t8eg7knd t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t34 + 124, 0);
                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t34), t33);
                ((uint8_t *)&t34)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t34);
                goto gm_fdone;
            }
        }
        void * t35 = F.l0;
        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 48));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)gm_cspi4h2fe0a));
        gm_b0_1 t38 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t35, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t39 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tafvjh6cpln4f t40;
            memset(&t40, 0, sizeof t40);
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)2ULL));
            GM_ST(void *, ((uint8_t *)&t40 + 8), t39);
            gm_th4q2t8eg7knd t41;
            GM_ST(uint8_t, (uint8_t *)&t41 + 121, 0);
            GM_ST(uint16_t, (uint8_t *)&t41 + 122, 0);
            GM_ST(uint32_t, (uint8_t *)&t41 + 124, 0);
            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t41), t40);
            ((uint8_t *)&t41)[120] = 1;
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
            GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t41);
            goto gm_fdone;
        }
    }
    void * t42 = F.l0;
    gm_tl874t2atnlh3 t43 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t42));
    gm_l4 = t43;
    gm_l5 = ((void *)0);
    gm_l6 = ((uint8_t)0);
    void * t44 = F.l0;
    gm_t9qkh0rsooc8d t45;
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)56ULL));
    uint8_t t46 = gm_f_eat_qmock9g(t44, t45);
    if (t46) {
        {
            void * t47 = F.l0;
            gm_f_parse_type_2m93dtq((void *)&gm_l15, (void *)NULL, cx, NULL, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t48 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t48) {
        } else {
            memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
            ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t49 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l15) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t49;
        }
        void * t50 = F.l0;
        gm_t9qkh0rsooc8d t51;
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)56ULL));
        uint8_t t52 = gm_f_eat_qmock9g(t50, t51);
        if (t52) {
            gm_l6 = ((uint8_t)1);
        } else {
            void * t53 = F.l0;
            gm_b16_8 t54;
            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_scr7nb74j7vhg));
            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(40));
            gm_t9qkh0rsooc8d t55;
            GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)22ULL));
            gm_t0u0j6voh3loe t56 = gm_f_expect_ijgfrs1((void *)NULL, cx, NULL, t53, t55, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t56;
            uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (t57) {
            } else {
                memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l16) + 4));
        }
    } else {
        {
            void * t59 = F.l0;
            gm_f_bump_q2i40re((void *)&gm_l17, t59);
        }
        {
            gm_t9qkh0rsooc8d t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)54ULL));
            gm_t3fcbuehh3bs2 t61 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l17));
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&t61) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
            if (t63) {
                gm_t9qkh0rsooc8d t64 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t61) + 8));
                t63 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t64), ((uint8_t *)&t60));
            }
            uint8_t t65 = (uint8_t)(t63);
            gm_t3fcbuehh3bs2 t66;
            GM_ST(uint8_t, (uint8_t *)&t66 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t66 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t66 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t66 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t66 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t66 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t66 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 8), t60);
            gm_l6 = t65;
        }
    }
    {
        void * t67 = F.l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l18, (void *)NULL, cx, NULL, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t68) {
    } else {
        memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l18) + 8), 96);
    }
    {
        {
            {
                {
                    uint8_t t69 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                    if (t69) {
                        goto gm_lb4;
                    }
                    gm_l19 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l19 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 510, 8);
            }
gm_lb3:;
            uint8_t t70 = gm_l19;
            if (!t70) {
                goto gm_lb2;
            }
            void * t71 = F.l0;
            gm_t9qkh0rsooc8d t72;
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)6ULL));
            uint8_t t73 = gm_f_at_kw_p0r3sr9(t71, t72);
            if (!t73) {
                goto gm_lb2;
            }
            {
                void * t74 = (void *)((uint8_t *)&F.l1);
                gm_f_plain_names_j487325((void *)&gm_l21, (void *)NULL, cx, NULL, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                    if (t75) {
                        goto gm_lb7;
                    }
                    gm_l20 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l20 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 511, 12);
            }
gm_lb6:;
            uint8_t t76 = gm_l20;
            if (t76) {
                void * t77 = F.l0;
                void * t78 = F.l0;
                gm_tl874t2atnlh3 t79 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t78));
                gm_b16_8 t80;
                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_s3abnrqgcebg2));
                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(70));
                gm_b0_1 t81 = gm_f_report_djvi2hf((void *)NULL, cx, NULL, t77, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t82 = F.l0;
                    gm_tchftectkig9o t83 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
                    gm_t5si4verbkncp t84 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l7));
                    gm_f_parse_let_else_e2n01r7((void *)&gm_l22, (void *)NULL, cx, NULL, t82, &t83, &t84);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                if (t85) {
                } else {
                    memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                    ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    gm_tafvjh6cpln4f t86 = GM_LD(gm_tafvjh6cpln4f, (((uint8_t *)&gm_l22) + 8));
                    gm_th4q2t8eg7knd t87;
                    GM_ST(uint8_t, (uint8_t *)&t87 + 121, 0);
                    GM_ST(uint16_t, (uint8_t *)&t87 + 122, 0);
                    GM_ST(uint32_t, (uint8_t *)&t87 + 124, 0);
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t87), t86);
                    ((uint8_t *)&t87)[120] = 1;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                    GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t87);
                    goto gm_fdone;
                }
            }
            {
                gm_tl874t2atnlh3 t88 = gm_l4;
                gm_b16_8 t89;
                GM_ST(void *, (uint8_t *)&t89, (void *)(gm_s66f1c3vfs9g1));
                GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(86));
                gm_t4gut2c9fj1kt t90;
                gm_f_error_s6hn871((void *)&t90, (void *)NULL, cx, NULL, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t90;
            }
            void * t91 = (void *)((uint8_t *)&F.l8);
            gm_b16_8 t92;
            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s4kh79b1n92pm));
            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(9));
            gm_tl874t2atnlh3 t93 = gm_l4;
            gm_b16_8 t94;
            GM_ST(void *, (uint8_t *)&t94, (void *)(gm_sh0j2ggs1vvoa));
            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(1));
            gm_b0_1 t95 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t91, t92, t93, t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t96 = F.l0;
                gm_b0_1 t97 = gm_f_report_diag_big1nsf((void *)NULL, cx, NULL, t96, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t98 = F.l0;
                gm_tchftectkig9o t99 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
                gm_t5si4verbkncp t100 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l7));
                gm_f_parse_let_else_e2n01r7((void *)&gm_l23, (void *)NULL, cx, NULL, t98, &t99, &t100);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t101 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
            if (t101) {
            } else {
                memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_tafvjh6cpln4f t102 = GM_LD(gm_tafvjh6cpln4f, (((uint8_t *)&gm_l23) + 8));
                gm_th4q2t8eg7knd t103;
                GM_ST(uint8_t, (uint8_t *)&t103 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t103 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 124, 0);
                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t103), t102);
                ((uint8_t *)&t103)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t103);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t104 = (void *)((uint8_t *)&F.l1);
                gm_f_plain_names_j487325((void *)&gm_l24, (void *)NULL, cx, NULL, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
            if (!t105) {
                goto gm_lb10;
            }
            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
            gm_l9 = t106;
            uint8_t t107 = gm_l6;
            if (t107) {
                gm_t9qkh0rsooc8d t108;
                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)0ULL));
                gm_l10 = t108;
            } else {
                gm_t9qkh0rsooc8d t109;
                GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
                gm_l10 = t109;
            }
            {
                void * t110 = F.l0;
                uint32_t t111 = gm_f_next_id_a7upaf4(t110);
                gm_b16_8 t112 = gm_l9;
                void * t113 = gm_l5;
                gm_t9qkh0rsooc8d t114 = gm_l10;
                void * t115 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t116 = F.l0;
                uint32_t t117 = gm_l2;
                gm_tl874t2atnlh3 t118 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t116, t117));
                GM_ST(uint32_t, (uint8_t *)&F.l11 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&F.l11 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l11 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l11 + 36, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l11 + 60, 0);
                GM_ST(uint32_t, ((uint8_t *)&F.l11 + 0), t111);
                GM_ST(gm_b16_8, ((uint8_t *)&F.l11 + 8), t112);
                GM_ST(void *, ((uint8_t *)&F.l11 + 24), t113);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l11 + 32), t114);
                GM_ST(void *, ((uint8_t *)&F.l11 + 40), t115);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l11 + 48), t118);
            }
            {
                gm_b16_8 t119 = gm_f_empty_slice_atlcs4j();
                gm_tv2uf4leil5hq t120 = GM_LD(gm_tv2uf4leil5hq, ((uint8_t *)&F.l11));
                gm_taiafe1jasg4m t121;
                GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t119);
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t121 + 16), t120);
                gm_tafvjh6cpln4f t122;
                memset(&t122, 0, sizeof t122);
                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)0ULL));
                GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t122 + 8), t121);
                gm_th4q2t8eg7knd t123;
                GM_ST(uint8_t, (uint8_t *)&t123 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t123 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t123 + 124, 0);
                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t123), t122);
                ((uint8_t *)&t123)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t123);
                goto gm_fdone;
            }
        }
gm_lb10:;
    }
gm_lb9:;
    {
        void * t124 = gm_l5;
        uint8_t t125 = gm_l6;
        gm_tchftectkig9o t126 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
        if (t125) {
            gm_t9qkh0rsooc8d t127;
            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)0ULL));
            gm_l25 = t127;
        } else {
            gm_t9qkh0rsooc8d t128;
            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)1ULL));
            gm_l25 = t128;
        }
        gm_t9qkh0rsooc8d t129 = gm_l25;
        void * t130 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tjq46te6nlq77 t131;
        GM_ST(uint8_t, (uint8_t *)&t131 + 73, 0);
        GM_ST(uint16_t, (uint8_t *)&t131 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t131 + 76, 0);
        GM_ST(gm_tchftectkig9o, ((uint8_t *)&t131 + 0), t126);
        GM_ST(void *, ((uint8_t *)&t131 + 64), t124);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t131 + 72), t129);
        GM_ST(void *, ((uint8_t *)&t131 + 80), t130);
        gm_tafvjh6cpln4f t132;
        GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t132 + 96, 0);
        GM_ST(uint64_t, (uint8_t *)&t132 + 104, 0);
        GM_ST(uint64_t, (uint8_t *)&t132 + 112, 0);
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)6ULL));
        GM_ST(gm_tjq46te6nlq77, ((uint8_t *)&t132 + 8), t131);
        gm_th4q2t8eg7knd t133;
        GM_ST(uint8_t, (uint8_t *)&t133 + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&t133 + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&t133 + 124, 0);
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t133), t132);
        ((uint8_t *)&t133)[120] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
        GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t133);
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
__attribute__((aligned(4))) void gm_f_parse_pattern_binding_llafqnj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_pattern_binding_llafqnj F;
    uint32_t gm_l2; /* start */
    gm_tl874t2atnlh3 gm_l4; /* op */
    void * gm_l5; /* ty */
    uint8_t gm_l6; /* is_const */
    gm_b16_8 gm_l9; /* names */
    gm_t9qkh0rsooc8d gm_l10; /* kind */
    GM_STACK_CHECK(&F, 4260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_tvsta7bc9agmp gm_l12;
    gm_t5asan7c3lidi gm_l13;
    gm_t2r7ck70p94ua gm_l14;
    gm_t5asan7c3lidi gm_l15;
    gm_t0u0j6voh3loe gm_l16;
    gm_tm4pc0emhrv1g gm_l17;
    gm_t5asan7c3lidi gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_t2r7ck70p94ua gm_l22;
    gm_t2r7ck70p94ua gm_l23;
    gm_th2lqbo77pvsc gm_l24;
    gm_t9qkh0rsooc8d gm_l25;
    void * t12 = F.l0;
    uint8_t t13 = gm_f_pattern_binds_ahead_o32bumc(t12);
    uint8_t t14 = (uint8_t)!t13;
    if (t14) {
        gm_th4q2t8eg7knd t15;
        memset(&t15, 0, sizeof t15);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
        GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    {
        void * t16 = F.l0;
        gm_closure t17 = ((gm_closure){(void *)gm_f_fn_ea33ol4, (void *)&F.h, cx});
        gm_f_speculate_j6q99ri_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t16, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l12))[64] != 0);
    if (t18) {
        memmove(((uint8_t *)&F.l1), ((uint8_t *)&gm_l12), 64);
    } else {
        gm_th4q2t8eg7knd t19;
        memset(&t19, 0, sizeof t19);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
        GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    uint32_t t20 = GM_LD(uint32_t, ((((uint8_t *)&F.l1) + 48) + 4));
    gm_l2 = t20;
    void * t21 = F.l0;
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)22ULL));
    uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
    if (t23) {
        {
            void * t24 = F.l0;
            gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t24);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t25 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
        if (t25) {
        } else {
            memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
            ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l13) + 8), 96);
        }
        void * t26 = F.l0;
        gm_t9qkh0rsooc8d t27;
        GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)6ULL));
        uint8_t t28 = gm_f_at_kw_p0r3sr9(t26, t27);
        if (t28) {
            {
                void * t29 = F.l0;
                gm_tchftectkig9o t30 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
                gm_t5si4verbkncp t31 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l3));
                gm_f_parse_let_else_e2n01r7_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t29, &t30, &t31);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t32 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
            if (t32) {
            } else {
                memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_tafvjh6cpln4f t33 = GM_LD(gm_tafvjh6cpln4f, (((uint8_t *)&gm_l14) + 8));
                gm_th4q2t8eg7knd t34;
                GM_ST(uint8_t, (uint8_t *)&t34 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t34 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t34 + 124, 0);
                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t34), t33);
                ((uint8_t *)&t34)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t34);
                goto gm_fdone;
            }
        }
        void * t35 = F.l0;
        gm_tl874t2atnlh3 t36 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l1) + 48));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)gm_cspi4h2fe0a));
        gm_b0_1 t38 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t35, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            void * t39 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tafvjh6cpln4f t40;
            memset(&t40, 0, sizeof t40);
            GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)2ULL));
            GM_ST(void *, ((uint8_t *)&t40 + 8), t39);
            gm_th4q2t8eg7knd t41;
            GM_ST(uint8_t, (uint8_t *)&t41 + 121, 0);
            GM_ST(uint16_t, (uint8_t *)&t41 + 122, 0);
            GM_ST(uint32_t, (uint8_t *)&t41 + 124, 0);
            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t41), t40);
            ((uint8_t *)&t41)[120] = 1;
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
            GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t41);
            goto gm_fdone;
        }
    }
    void * t42 = F.l0;
    gm_tl874t2atnlh3 t43 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t42));
    gm_l4 = t43;
    gm_l5 = ((void *)0);
    gm_l6 = ((uint8_t)0);
    void * t44 = F.l0;
    gm_t9qkh0rsooc8d t45;
    GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)56ULL));
    uint8_t t46 = gm_f_eat_qmock9g(t44, t45);
    if (t46) {
        {
            void * t47 = F.l0;
            gm_f_parse_type_2m93dtq_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t48 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
        if (t48) {
        } else {
            memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
            ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t49 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l15) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t49;
        }
        void * t50 = F.l0;
        gm_t9qkh0rsooc8d t51;
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)56ULL));
        uint8_t t52 = gm_f_eat_qmock9g(t50, t51);
        if (t52) {
            gm_l6 = ((uint8_t)1);
        } else {
            void * t53 = F.l0;
            gm_b16_8 t54;
            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_scr7nb74j7vhg));
            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(40));
            gm_t9qkh0rsooc8d t55;
            GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)22ULL));
            gm_t0u0j6voh3loe t56 = gm_f_expect_ijgfrs1_sso7d0d((void *)NULL, cx, NULL, t53, t55, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t56;
            uint8_t t57 = (uint8_t)!((((uint8_t *)&gm_l16))[0] != 0);
            if (t57) {
            } else {
                memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            gm_tl874t2atnlh3 t58 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l16) + 4));
        }
    } else {
        {
            void * t59 = F.l0;
            gm_f_bump_q2i40re((void *)&gm_l17, t59);
        }
        {
            gm_t9qkh0rsooc8d t60;
            GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)54ULL));
            gm_t3fcbuehh3bs2 t61 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&gm_l17));
            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&t61) + 0));
            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)8ULL));
            if (t63) {
                gm_t9qkh0rsooc8d t64 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t61) + 8));
                t63 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t64), ((uint8_t *)&t60));
            }
            uint8_t t65 = (uint8_t)(t63);
            gm_t3fcbuehh3bs2 t66;
            GM_ST(uint8_t, (uint8_t *)&t66 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t66 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
            GM_ST(uint8_t, (uint8_t *)&t66 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t66 + 10, 0);
            GM_ST(uint32_t, (uint8_t *)&t66 + 12, 0);
            GM_ST(uint64_t, (uint8_t *)&t66 + 16, 0);
            GM_ST(uint64_t, (uint8_t *)&t66 + 24, 0);
            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)8ULL));
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 8), t60);
            gm_l6 = t65;
        }
    }
    {
        void * t67 = F.l0;
        gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t68 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
    if (t68) {
    } else {
        memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l18) + 8), 96);
    }
    {
        {
            {
                {
                    uint8_t t69 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                    if (t69) {
                        goto gm_lb4;
                    }
                    gm_l19 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l19 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 510, 8);
            }
gm_lb3:;
            uint8_t t70 = gm_l19;
            if (!t70) {
                goto gm_lb2;
            }
            void * t71 = F.l0;
            gm_t9qkh0rsooc8d t72;
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)6ULL));
            uint8_t t73 = gm_f_at_kw_p0r3sr9(t71, t72);
            if (!t73) {
                goto gm_lb2;
            }
            {
                void * t74 = (void *)((uint8_t *)&F.l1);
                gm_f_plain_names_j487325_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t74);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t75 = (uint8_t)((((uint8_t *)&gm_l21))[16] != 0);
                    if (t75) {
                        goto gm_lb7;
                    }
                    gm_l20 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l20 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 511, 12);
            }
gm_lb6:;
            uint8_t t76 = gm_l20;
            if (t76) {
                void * t77 = F.l0;
                void * t78 = F.l0;
                gm_tl874t2atnlh3 t79 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t78));
                gm_b16_8 t80;
                GM_ST(void *, (uint8_t *)&t80, (void *)(gm_s3abnrqgcebg2));
                GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(70));
                gm_b0_1 t81 = gm_f_report_djvi2hf_sso7d0d((void *)NULL, cx, NULL, t77, t79, t80);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    void * t82 = F.l0;
                    gm_tchftectkig9o t83 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
                    gm_t5si4verbkncp t84 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l7));
                    gm_f_parse_let_else_e2n01r7_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t82, &t83, &t84);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t85 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                if (t85) {
                } else {
                    memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                    ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                {
                    gm_tafvjh6cpln4f t86 = GM_LD(gm_tafvjh6cpln4f, (((uint8_t *)&gm_l22) + 8));
                    gm_th4q2t8eg7knd t87;
                    GM_ST(uint8_t, (uint8_t *)&t87 + 121, 0);
                    GM_ST(uint16_t, (uint8_t *)&t87 + 122, 0);
                    GM_ST(uint32_t, (uint8_t *)&t87 + 124, 0);
                    GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t87), t86);
                    ((uint8_t *)&t87)[120] = 1;
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                    ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                    GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t87);
                    goto gm_fdone;
                }
            }
            {
                gm_tl874t2atnlh3 t88 = gm_l4;
                gm_b16_8 t89;
                GM_ST(void *, (uint8_t *)&t89, (void *)(gm_s66f1c3vfs9g1));
                GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(86));
                gm_t4gut2c9fj1kt t90;
                gm_f_error_s6hn871_sso7d0d((void *)&t90, (void *)NULL, cx, NULL, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l8 = t90;
            }
            void * t91 = (void *)((uint8_t *)&F.l8);
            gm_b16_8 t92;
            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s4kh79b1n92pm));
            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(9));
            gm_tl874t2atnlh3 t93 = gm_l4;
            gm_b16_8 t94;
            GM_ST(void *, (uint8_t *)&t94, (void *)(gm_sh0j2ggs1vvoa));
            GM_ST(uintptr_t, (uint8_t *)&t94 + 8, (uintptr_t)(1));
            gm_b0_1 t95 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t91, t92, t93, t94);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t96 = F.l0;
                gm_b0_1 t97 = gm_f_report_diag_big1nsf_sso7d0d((void *)NULL, cx, NULL, t96, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t98 = F.l0;
                gm_tchftectkig9o t99 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
                gm_t5si4verbkncp t100 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l7));
                gm_f_parse_let_else_e2n01r7_sso7d0d((void *)&gm_l23, (void *)NULL, cx, NULL, t98, &t99, &t100);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t101 = (uint8_t)!((((uint8_t *)&gm_l23))[0] != 0);
            if (t101) {
            } else {
                memset(&(*(gm_tsb0jkvp3a17g *)gm_out), 0, sizeof (*(gm_tsb0jkvp3a17g *)gm_out));
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_tafvjh6cpln4f t102 = GM_LD(gm_tafvjh6cpln4f, (((uint8_t *)&gm_l23) + 8));
                gm_th4q2t8eg7knd t103;
                GM_ST(uint8_t, (uint8_t *)&t103 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t103 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t103 + 124, 0);
                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t103), t102);
                ((uint8_t *)&t103)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t103);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            {
                void * t104 = (void *)((uint8_t *)&F.l1);
                gm_f_plain_names_j487325_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
            if (!t105) {
                goto gm_lb10;
            }
            gm_b16_8 t106 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
            gm_l9 = t106;
            uint8_t t107 = gm_l6;
            if (t107) {
                gm_t9qkh0rsooc8d t108;
                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)0ULL));
                gm_l10 = t108;
            } else {
                gm_t9qkh0rsooc8d t109;
                GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
                gm_l10 = t109;
            }
            {
                void * t110 = F.l0;
                uint32_t t111 = gm_f_next_id_a7upaf4(t110);
                gm_b16_8 t112 = gm_l9;
                void * t113 = gm_l5;
                gm_t9qkh0rsooc8d t114 = gm_l10;
                void * t115 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t116 = F.l0;
                uint32_t t117 = gm_l2;
                gm_tl874t2atnlh3 t118 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t116, t117));
                GM_ST(uint32_t, (uint8_t *)&F.l11 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&F.l11 + 33, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l11 + 34, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l11 + 36, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l11 + 60, 0);
                GM_ST(uint32_t, ((uint8_t *)&F.l11 + 0), t111);
                GM_ST(gm_b16_8, ((uint8_t *)&F.l11 + 8), t112);
                GM_ST(void *, ((uint8_t *)&F.l11 + 24), t113);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l11 + 32), t114);
                GM_ST(void *, ((uint8_t *)&F.l11 + 40), t115);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l11 + 48), t118);
            }
            {
                gm_b16_8 t119 = gm_f_empty_slice_atlcs4j();
                gm_tv2uf4leil5hq t120 = GM_LD(gm_tv2uf4leil5hq, ((uint8_t *)&F.l11));
                gm_taiafe1jasg4m t121;
                GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t119);
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&t121 + 16), t120);
                gm_tafvjh6cpln4f t122;
                memset(&t122, 0, sizeof t122);
                GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)0ULL));
                GM_ST(gm_taiafe1jasg4m, ((uint8_t *)&t122 + 8), t121);
                gm_th4q2t8eg7knd t123;
                GM_ST(uint8_t, (uint8_t *)&t123 + 121, 0);
                GM_ST(uint16_t, (uint8_t *)&t123 + 122, 0);
                GM_ST(uint32_t, (uint8_t *)&t123 + 124, 0);
                GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t123), t122);
                ((uint8_t *)&t123)[120] = 1;
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
                GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t123);
                goto gm_fdone;
            }
        }
gm_lb10:;
    }
gm_lb9:;
    {
        void * t124 = gm_l5;
        uint8_t t125 = gm_l6;
        gm_tchftectkig9o t126 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l1));
        if (t125) {
            gm_t9qkh0rsooc8d t127;
            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)0ULL));
            gm_l25 = t127;
        } else {
            gm_t9qkh0rsooc8d t128;
            GM_ST(uint8_t, ((uint8_t *)&t128 + 0), ((uint8_t)1ULL));
            gm_l25 = t128;
        }
        gm_t9qkh0rsooc8d t129 = gm_l25;
        void * t130 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tjq46te6nlq77 t131;
        GM_ST(uint8_t, (uint8_t *)&t131 + 73, 0);
        GM_ST(uint16_t, (uint8_t *)&t131 + 74, 0);
        GM_ST(uint32_t, (uint8_t *)&t131 + 76, 0);
        GM_ST(gm_tchftectkig9o, ((uint8_t *)&t131 + 0), t126);
        GM_ST(void *, ((uint8_t *)&t131 + 64), t124);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t131 + 72), t129);
        GM_ST(void *, ((uint8_t *)&t131 + 80), t130);
        gm_tafvjh6cpln4f t132;
        GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t132 + 96, 0);
        GM_ST(uint64_t, (uint8_t *)&t132 + 104, 0);
        GM_ST(uint64_t, (uint8_t *)&t132 + 112, 0);
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)6ULL));
        GM_ST(gm_tjq46te6nlq77, ((uint8_t *)&t132 + 8), t131);
        gm_th4q2t8eg7knd t133;
        GM_ST(uint8_t, (uint8_t *)&t133 + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&t133 + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&t133 + 124, 0);
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t133), t132);
        ((uint8_t *)&t133)[120] = 1;
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out))[0] = 0;
        GM_ST(gm_th4q2t8eg7knd, ((uint8_t *)&(*(gm_tsb0jkvp3a17g *)gm_out) + 8), t133);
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
inline __attribute__((aligned(4))) void gm_f_parse_rhs_9susfpi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_parse_rhs_9susfpi F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* targets */
    gm_tl874t2atnlh3 gm_l4; /* last */
    GM_STACK_CHECK(&F, 1270u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5asan7c3lidi gm_l5;
    uint8_t gm_l6;
    gm_t5asan7c3lidi gm_l7;
    {
        void * t5 = gm_l0;
        gm_f_parse_expr_bkb2n6e((void *)&gm_l5, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t6) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 96);
    }
    uint64_t t7 = gm_l1;
    uint8_t t8 = (t7 < ((uint64_t)2ULL));
    if (t8) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t9 = gm_l0;
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)57ULL));
        uint8_t t11 = gm_f_at_54906rm(t9, t10);
        uint8_t t12 = (uint8_t)!t11;
        gm_l6 = t12;
    }
    uint8_t t13 = gm_l6;
    if (t13) {
        gm_t5si4verbkncp t14 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_fvvkq82((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_t1s75i08qtptd t17;
        memset(&t17, 0, sizeof t17);
        gm_t5si4verbkncp t18 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        gm_t73fjcitlc1g0 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 137, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 138, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 140, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t19 + 0), t17);
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t19 + 40), t18);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 136), ((uint8_t)0));
        gm_b0_1 t20 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t16, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t21 = gm_l0;
            gm_t9qkh0rsooc8d t22;
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
            uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = (void *)((uint8_t *)&F.l3);
                gm_t1s75i08qtptd t25;
                memset(&t25, 0, sizeof t25);
                void * t26 = gm_l0;
                gm_f_parse_expr_bkb2n6e((void *)&gm_l7, (void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t27) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_t5si4verbkncp t28 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)&gm_l7) + 8));
                gm_t73fjcitlc1g0 t29;
                GM_ST(uint8_t, (uint8_t *)&t29 + 137, 0);
                GM_ST(uint16_t, (uint8_t *)&t29 + 138, 0);
                GM_ST(uint32_t, (uint8_t *)&t29 + 140, 0);
                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t29 + 0), t25);
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t29 + 40), t28);
                GM_ST(uint8_t, ((uint8_t *)&t29 + 136), ((uint8_t)0));
                gm_b0_1 t30 = gm_f_push_l8mrumu((void *)NULL, cx, NULL, t24, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t31 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint64_t x36 = t33;
    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
    if (o35) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 92, 19);
    uint64_t t37 = r34;
    if ((uintptr_t)t37 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t37, t32, gm_srcp33bek143l58, 92, 13);
    gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t31) + (uintptr_t)t37 * 144) + 40) + 80));
    gm_l4 = t38;
    {
        void * t39 = gm_l0;
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
        gm_tl874t2atnlh3 t42 = gm_l4;
        gm_tgred596vnmpr t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)10ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 8), t40);
        gm_tl874t2atnlh3 t44 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t41), GM_CONV(gm_cseahvg8v7p0vs, t42)));
        gm_t5si4verbkncp t45;
        gm_f_mk_expr_53qj7nd((void *)&t45, t39, &t43, GM_CONV(gm_cseahvg8v7p0vs, t44));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t45);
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
inline __attribute__((aligned(4))) void gm_f_parse_rhs_9susfpi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_parse_rhs_9susfpi F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* targets */
    gm_tl874t2atnlh3 gm_l4; /* last */
    GM_STACK_CHECK(&F, 1270u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5asan7c3lidi gm_l5;
    uint8_t gm_l6;
    gm_t5asan7c3lidi gm_l7;
    {
        void * t5 = gm_l0;
        gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t6 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t6) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l5) + 8), 96);
    }
    uint64_t t7 = gm_l1;
    uint8_t t8 = (t7 < ((uint64_t)2ULL));
    if (t8) {
        gm_l6 = ((uint8_t)1);
    } else {
        void * t9 = gm_l0;
        gm_t9qkh0rsooc8d t10;
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)57ULL));
        uint8_t t11 = gm_f_at_54906rm(t9, t10);
        uint8_t t12 = (uint8_t)!t11;
        gm_l6 = t12;
    }
    uint8_t t13 = gm_l6;
    if (t13) {
        gm_t5si4verbkncp t14 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t14);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_fvvkq82_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t15;
    }
    {
        void * t16 = (void *)((uint8_t *)&F.l3);
        gm_t1s75i08qtptd t17;
        memset(&t17, 0, sizeof t17);
        gm_t5si4verbkncp t18 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l2));
        gm_t73fjcitlc1g0 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 137, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 138, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 140, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t19 + 0), t17);
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t19 + 40), t18);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 136), ((uint8_t)0));
        gm_b0_1 t20 = gm_f_push_l8mrumu_sso7d0d((void *)NULL, cx, NULL, t16, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t21 = gm_l0;
            gm_t9qkh0rsooc8d t22;
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)57ULL));
            uint8_t t23 = gm_f_eat_qmock9g(t21, t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                void * t24 = (void *)((uint8_t *)&F.l3);
                gm_t1s75i08qtptd t25;
                memset(&t25, 0, sizeof t25);
                void * t26 = gm_l0;
                gm_f_parse_expr_bkb2n6e_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t26);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t27 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                if (t27) {
                } else {
                    memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                    ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                    GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                    goto gm_fdone;
                }
                gm_t5si4verbkncp t28 = GM_LD(gm_t5si4verbkncp, (((uint8_t *)&gm_l7) + 8));
                gm_t73fjcitlc1g0 t29;
                GM_ST(uint8_t, (uint8_t *)&t29 + 137, 0);
                GM_ST(uint16_t, (uint8_t *)&t29 + 138, 0);
                GM_ST(uint32_t, (uint8_t *)&t29 + 140, 0);
                GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t29 + 0), t25);
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t29 + 40), t28);
                GM_ST(uint8_t, ((uint8_t *)&t29 + 136), ((uint8_t)0));
                gm_b0_1 t30 = gm_f_push_l8mrumu_sso7d0d((void *)NULL, cx, NULL, t24, &t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t31 = GM_LD(void *, ((uint8_t *)&F.l3));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
    uint64_t x36 = t33;
    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
    if (o35) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 92, 19);
    uint64_t t37 = r34;
    if ((uintptr_t)t37 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t37, t32, gm_srcp33bek143l58, 92, 13);
    gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t31) + (uintptr_t)t37 * 144) + 40) + 80));
    gm_l4 = t38;
    {
        void * t39 = gm_l0;
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t41 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l2) + 80));
        gm_tl874t2atnlh3 t42 = gm_l4;
        gm_tgred596vnmpr t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)10ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 8), t40);
        gm_tl874t2atnlh3 t44 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t41), GM_CONV(gm_cseahvg8v7p0vs, t42)));
        gm_t5si4verbkncp t45;
        gm_f_mk_expr_53qj7nd((void *)&t45, t39, &t43, GM_CONV(gm_cseahvg8v7p0vs, t44));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t45);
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
inline __attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_seq_expr_6up60aa F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    uint8_t gm_l2; /* block_like */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    GM_STACK_CHECK(&F, 1266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toubi40nq8q34 gm_l6;
    gm_toubi40nq8q34 gm_l7;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    void * t9 = gm_l0;
    uint8_t t10 = gm_f_starts_block_like_8e0988t(t9);
    gm_l2 = t10;
    {
        void * t11 = gm_l0;
        gm_f_parse_elem_0jqgk59((void *)&gm_l6, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 144);
    }
    {
        {
            uint8_t t13 = gm_l2;
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l0;
            uint8_t t15 = gm_f_after_brace_899jftv(t14);
            if (!t15) {
                goto gm_lb2;
            }
            {
                void * t16 = gm_l0;
                gm_t3fcbuehh3bs2 t17;
                gm_f_kind_k239kpg((void *)&t17, t16);
                uint8_t t18 = gm_f_continues_only_ukt38u7(&t17);
                if (!t18) {
                    goto gm_lb2;
                }
            }
            void * t19 = gm_l0;
            gm_b0_1 t20 = gm_f_stray_operator_gmqs969((void *)NULL, cx, NULL, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l0;
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)58ULL));
    uint8_t t23 = gm_f_at_54906rm(t21, t22);
    uint8_t t24 = (uint8_t)!t23;
    if (t24) {
        void * t25 = gm_l0;
        gm_t5si4verbkncp t26;
        gm_f_stmt_expr_vt80l79((void *)&t26, (void *)NULL, cx, NULL, t25, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t26);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_ir0h3tc((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t27;
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t29 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t28, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t30 = gm_l0;
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)58ULL));
            uint8_t t32 = gm_f_eat_qmock9g(t30, t31);
            if (!t32) {
                goto gm_lb3;
            }
            {
                {
                    void * t33 = gm_l0;
                    gm_t3fcbuehh3bs2 t34;
                    gm_f_kind_k239kpg((void *)&t34, t33);
                    gm_t9qkh0rsooc8d t35;
                    GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)57ULL));
                    gm_t9qkh0rsooc8d t36;
                    GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)63ULL));
                    gm_t9qkh0rsooc8d t37;
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)65ULL));
                    gm_t9qkh0rsooc8d t38;
                    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)67ULL));
                    gm_t3fcbuehh3bs2 t39;
                    GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t39 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t39 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t39 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)9ULL));
                    gm_t3fcbuehh3bs2 t40;
                    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t40 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t40 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t40 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 8), t35);
                    gm_t3fcbuehh3bs2 t41;
                    GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t41 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t41 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t41 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t41 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t41 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t41 + 8), t36);
                    gm_t3fcbuehh3bs2 t42;
                    GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t42 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t42 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t42 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t42 + 8), t37);
                    gm_t3fcbuehh3bs2 t43;
                    GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t43 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t43 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t43 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t43 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t43 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t43 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t43 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 8), t38);
                    gm_tak1k6bk5qcen t44;
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 0), t39);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 32), t40);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 64), t41);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 96), t42);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 128), t43);
                    uint8_t t45 = 0;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 0, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 32, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 64, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 96, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 128, ((uint8_t *)&t34))) t45 = 1;
                    uint8_t t46 = (uint8_t)(t45);
                    if (t46) {
                        goto gm_lb3;
                    }
                }
                {
                    void * t47 = (void *)((uint8_t *)&F.l4);
                    void * t48 = gm_l0;
                    gm_f_parse_elem_0jqgk59((void *)&gm_l7, (void *)NULL, cx, NULL, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                    if (t49) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t50 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t47, &(*(gm_t3u9fpb8pe342 *)(((uint8_t *)&gm_l7) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t51 = gm_l0;
    uint32_t t52 = gm_l1;
    gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t51, t52));
    gm_l5 = t53;
    {
        void * t54 = gm_l0;
        void * t55 = gm_l0;
        uint32_t t56 = gm_f_next_id_a7upaf4(t55);
        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t58 = gm_l5;
        gm_t79rbdv4rafe5 t59;
        GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t59 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t59 + 0), t56);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t57);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t59 + 24), t58);
        gm_tl874t2atnlh3 t60 = gm_l5;
        gm_tgred596vnmpr t61;
        GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t61 + 8), t59);
        gm_t5si4verbkncp t62;
        gm_f_mk_expr_53qj7nd((void *)&t62, t54, &t61, GM_CONV(gm_cseahvg8v7p0vs, t60));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t62);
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
inline __attribute__((aligned(4))) void gm_f_parse_seq_expr_6up60aa_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_seq_expr_6up60aa F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    uint8_t gm_l2; /* block_like */
    gm_tl874t2atnlh3 gm_l5; /* whole */
    GM_STACK_CHECK(&F, 1266u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_toubi40nq8q34 gm_l6;
    gm_toubi40nq8q34 gm_l7;
    void * t7 = gm_l0;
    uint32_t t8 = gm_f_lo_fp82gt4(t7);
    gm_l1 = t8;
    void * t9 = gm_l0;
    uint8_t t10 = gm_f_starts_block_like_8e0988t(t9);
    gm_l2 = t10;
    {
        void * t11 = gm_l0;
        gm_f_parse_elem_0jqgk59_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t12) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 144);
    }
    {
        {
            uint8_t t13 = gm_l2;
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l0;
            uint8_t t15 = gm_f_after_brace_899jftv(t14);
            if (!t15) {
                goto gm_lb2;
            }
            {
                void * t16 = gm_l0;
                gm_t3fcbuehh3bs2 t17;
                gm_f_kind_k239kpg((void *)&t17, t16);
                uint8_t t18 = gm_f_continues_only_ukt38u7(&t17);
                if (!t18) {
                    goto gm_lb2;
                }
            }
            void * t19 = gm_l0;
            gm_b0_1 t20 = gm_f_stray_operator_gmqs969_sso7d0d((void *)NULL, cx, NULL, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l0;
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)58ULL));
    uint8_t t23 = gm_f_at_54906rm(t21, t22);
    uint8_t t24 = (uint8_t)!t23;
    if (t24) {
        void * t25 = gm_l0;
        gm_t5si4verbkncp t26;
        gm_f_stmt_expr_vt80l79_sso7d0d((void *)&t26, (void *)NULL, cx, NULL, t25, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t26);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t27;
        gm_f_list_ir0h3tc_sso7d0d((void *)&t27, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t27;
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t29 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t28, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t30 = gm_l0;
            gm_t9qkh0rsooc8d t31;
            GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)58ULL));
            uint8_t t32 = gm_f_eat_qmock9g(t30, t31);
            if (!t32) {
                goto gm_lb3;
            }
            {
                {
                    void * t33 = gm_l0;
                    gm_t3fcbuehh3bs2 t34;
                    gm_f_kind_k239kpg((void *)&t34, t33);
                    gm_t9qkh0rsooc8d t35;
                    GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)57ULL));
                    gm_t9qkh0rsooc8d t36;
                    GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)63ULL));
                    gm_t9qkh0rsooc8d t37;
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)65ULL));
                    gm_t9qkh0rsooc8d t38;
                    GM_ST(uint8_t, ((uint8_t *)&t38 + 0), ((uint8_t)67ULL));
                    gm_t3fcbuehh3bs2 t39;
                    GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t39 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t39 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t39 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)9ULL));
                    gm_t3fcbuehh3bs2 t40;
                    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t40 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t40 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t40 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t40 + 8), t35);
                    gm_t3fcbuehh3bs2 t41;
                    GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t41 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t41 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t41 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t41 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t41 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t41 + 8), t36);
                    gm_t3fcbuehh3bs2 t42;
                    GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t42 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t42 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t42 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t42 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t42 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t42 + 8), t37);
                    gm_t3fcbuehh3bs2 t43;
                    GM_ST(uint8_t, (uint8_t *)&t43 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t43 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t43 + 4, 0);
                    GM_ST(uint8_t, (uint8_t *)&t43 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t43 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t43 + 12, 0);
                    GM_ST(uint64_t, (uint8_t *)&t43 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&t43 + 24, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)8ULL));
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t43 + 8), t38);
                    gm_tak1k6bk5qcen t44;
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 0), t39);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 32), t40);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 64), t41);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 96), t42);
                    GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t44 + 128), t43);
                    uint8_t t45 = 0;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 0, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 32, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 64, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 96, ((uint8_t *)&t34))) t45 = 1;
                    if (gm_eqt7ftn1841u(((uint8_t *)&t44) + 128, ((uint8_t *)&t34))) t45 = 1;
                    uint8_t t46 = (uint8_t)(t45);
                    if (t46) {
                        goto gm_lb3;
                    }
                }
                {
                    void * t47 = (void *)((uint8_t *)&F.l4);
                    void * t48 = gm_l0;
                    gm_f_parse_elem_0jqgk59_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t48);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t49 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
                    if (t49) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t50 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t47, &(*(gm_t3u9fpb8pe342 *)(((uint8_t *)&gm_l7) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    void * t51 = gm_l0;
    uint32_t t52 = gm_l1;
    gm_tl874t2atnlh3 t53 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t51, t52));
    gm_l5 = t53;
    {
        void * t54 = gm_l0;
        void * t55 = gm_l0;
        uint32_t t56 = gm_f_next_id_a7upaf4(t55);
        gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t58 = gm_l5;
        gm_t79rbdv4rafe5 t59;
        GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t59 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t59 + 0), t56);
        GM_ST(gm_b16_8, ((uint8_t *)&t59 + 8), t57);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t59 + 24), t58);
        gm_tl874t2atnlh3 t60 = gm_l5;
        gm_tgred596vnmpr t61;
        GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t61 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t61 + 8), t59);
        gm_t5si4verbkncp t62;
        gm_f_mk_expr_53qj7nd((void *)&t62, t54, &t61, GM_CONV(gm_cseahvg8v7p0vs, t60));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t62);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_seq_until_4te5n7g(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_seq_until_4te5n7g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* close */
    gm_toh0ootodhjue gm_l2; /* old */
    uint32_t gm_l4; /* start */
    uint64_t gm_l5; /* before */
    uint8_t gm_l6; /* block_like */
    gm_tl874t2atnlh3 gm_l8; /* at */
    GM_STACK_CHECK(&F, 1114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l9;
    gm_toubi40nq8q34 gm_l10;
    uint8_t gm_l11;
    {
        void * t11 = gm_l0;
        gm_toh0ootodhjue t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t12 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t12 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t13 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t11, GM_CONV(gm_cs3cuou245tr5f, t12)));
        gm_l2 = t13;
        gm_trqfvmjtt4sij t14;
        gm_f_list_ir0h3tc((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_ld10_1;
        }
        F.l3 = t14;
        {
            for (;;) {
                void * t15 = gm_l0;
                gm_t9qkh0rsooc8d t16 = gm_l1;
                uint8_t t17 = gm_f_at_54906rm(t15, t16);
                uint8_t t18 = (uint8_t)!t17;
                if (!t18) {
                    goto gm_lb2;
                }
                void * t19 = gm_l0;
                uint8_t t20 = gm_f_at_eof_ebcpkv0(t19);
                uint8_t t21 = (uint8_t)!t20;
                if (!t21) {
                    goto gm_lb2;
                }
                {
                    void * t22 = gm_l0;
                    uint32_t t23 = gm_f_lo_fp82gt4(t22);
                    gm_l4 = t23;
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 72));
                    gm_l5 = t25;
                    void * t26 = gm_l0;
                    uint8_t t27 = gm_f_starts_block_like_8e0988t(t26);
                    gm_l6 = t27;
                    {
                        {
                            {
                                void * t28 = gm_l0;
                                gm_f_parse_elem_0jqgk59((void *)&gm_l10, (void *)NULL, cx, NULL, t28);
                                if (gm_unw.kind) {
                                    goto gm_ld10_1;
                                }
                            }
                            uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                            if (!t29) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l10) + 8), 144);
                            }
                            {
                                void * t30 = (void *)((uint8_t *)&F.l3);
                                gm_b0_1 t31 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t30, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l7)));
                                if (gm_unw.kind) {
                                    goto gm_ld10_1;
                                }
                            }
                            {
                                {
                                    void * t32 = gm_l0;
                                    gm_t9qkh0rsooc8d t33;
                                    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)58ULL));
                                    uint8_t t34 = gm_f_eat_qmock9g(t32, t33);
                                    uint8_t t35 = (uint8_t)!t34;
                                    if (!t35) {
                                        goto gm_lb8;
                                    }
                                    void * t36 = gm_l0;
                                    gm_t9qkh0rsooc8d t37 = gm_l1;
                                    uint8_t t38 = gm_f_at_54906rm(t36, t37);
                                    uint8_t t39 = (uint8_t)!t38;
                                    if (!t39) {
                                        goto gm_lb8;
                                    }
                                    uint8_t t40 = gm_l6;
                                    if (t40) {
                                        void * t41 = gm_l0;
                                        uint8_t t42 = gm_f_after_brace_899jftv(t41);
                                        gm_l11 = t42;
                                    } else {
                                        gm_l11 = ((uint8_t)0);
                                    }
                                    uint8_t t43 = gm_l11;
                                    uint8_t t44 = (uint8_t)!t43;
                                    if (t44) {
                                        void * t45 = gm_l0;
                                        gm_t9qkh0rsooc8d t46 = gm_l1;
                                        gm_b0_1 t47 = gm_f_missing_semi_ovd1mee((void *)NULL, cx, NULL, t45, t46);
                                        if (gm_unw.kind) {
                                            goto gm_ld10_1;
                                        }
                                        void * t48 = gm_l0;
                                        void * t49 = gm_l0;
                                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)t49) + 72));
                                        gm_t9qkh0rsooc8d t51 = gm_l1;
                                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&t51) + 0));
                                        uint8_t t53 = (uint8_t)(!(t52 == ((uint8_t)67ULL)));
                                        gm_t9qkh0rsooc8d t54;
                                        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)67ULL));
                                        gm_f_recover_from_mjv4u61(t48, t50, t53);
                                    } else {
                                        void * t55 = gm_l0;
                                        gm_t3fcbuehh3bs2 t56;
                                        gm_f_kind_k239kpg((void *)&t56, t55);
                                        uint8_t t57 = gm_f_continues_only_ukt38u7(&t56);
                                        if (t57) {
                                            void * t58 = gm_l0;
                                            gm_b0_1 t59 = gm_f_stray_operator_gmqs969((void *)NULL, cx, NULL, t58);
                                            if (gm_unw.kind) {
                                                goto gm_ld10_1;
                                            }
                                            void * t60 = gm_l0;
                                            void * t61 = gm_l0;
                                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t61) + 72));
                                            gm_t9qkh0rsooc8d t63 = gm_l1;
                                            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&t63) + 0));
                                            uint8_t t65 = (uint8_t)(!(t64 == ((uint8_t)67ULL)));
                                            gm_t9qkh0rsooc8d t66;
                                            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)67ULL));
                                            gm_f_recover_from_mjv4u61(t60, t62, t65);
                                        }
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                            }
gm_lb7:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t67 = gm_l0;
                        uint64_t t68 = gm_l5;
                        gm_t9qkh0rsooc8d t69 = gm_l1;
                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&t69) + 0));
                        uint8_t t71 = (uint8_t)(!(t70 == ((uint8_t)67ULL)));
                        gm_t9qkh0rsooc8d t72;
                        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)67ULL));
                        gm_f_recover_from_mjv4u61(t67, t68, t71);
                        void * t73 = gm_l0;
                        uint32_t t74 = gm_l4;
                        gm_tl874t2atnlh3 t75 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t73, t74));
                        gm_l8 = t75;
                        {
                            void * t76 = (void *)((uint8_t *)&F.l3);
                            void * t77 = gm_l0;
                            uint32_t t78 = gm_f_next_id_a7upaf4(t77);
                            void * t79 = gm_l0;
                            gm_tl874t2atnlh3 t80 = gm_l8;
                            gm_t5si4verbkncp t81;
                            gm_f_error_expr_dhdi86k((void *)&t81, t79, GM_CONV(gm_cseahvg8v7p0vs, t80));
                            void * t82 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &t81);
                            if (gm_unw.kind) {
                                goto gm_ld10_1;
                            }
                            gm_tl874t2atnlh3 t83 = gm_l8;
                            gm_tafvjh6cpln4f t84;
                            memset(&t84, 0, sizeof t84);
                            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t84 + 8), t82);
                            gm_t3u9fpb8pe342 t85;
                            GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t85 + 140, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t78);
                            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t85 + 8), t84);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t85 + 128), t83);
                            gm_b0_1 t86 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t76, &t85);
                            if (gm_unw.kind) {
                                goto gm_ld10_1;
                            }
                        }
                    }
gm_lb5:;
                    void * t87 = gm_l0;
                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t87) + 72));
                    uint64_t t89 = gm_l5;
                    uint8_t t90 = ((t88 == t89));
                    if (t90) {
                        void * t91 = gm_l0;
                        gm_tm4pc0emhrv1g t92;
                        gm_f_bump_q2i40re((void *)&t92, t91);
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l9 = t93;
    }
    {
        void * t95 = gm_l0;
        gm_toh0ootodhjue t96 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t95) + 128), t96);
    }
    goto gm_ls97;
gm_ld10_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t99 = gm_l0;
        gm_toh0ootodhjue t100 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t99) + 128), t100);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls97:;
gm_lb1:;
    gm_b16_8 t101 = gm_l9;
    F.ret = t101;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_parse_seq_until_4te5n7g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1) {
    struct gm_fr_parse_seq_until_4te5n7g F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* close */
    gm_toh0ootodhjue gm_l2; /* old */
    uint32_t gm_l4; /* start */
    uint64_t gm_l5; /* before */
    uint8_t gm_l6; /* block_like */
    gm_tl874t2atnlh3 gm_l8; /* at */
    GM_STACK_CHECK(&F, 1114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l9;
    gm_toubi40nq8q34 gm_l10;
    uint8_t gm_l11;
    {
        void * t11 = gm_l0;
        gm_toh0ootodhjue t12;
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t12 + 1), ((uint8_t)0));
        GM_ST(uint8_t, ((uint8_t *)&t12 + 2), ((uint8_t)0));
        gm_toh0ootodhjue t13 = GM_CONV(gm_toh0ootodhjue, gm_f_set_restr_p85qqmv(t11, GM_CONV(gm_cs3cuou245tr5f, t12)));
        gm_l2 = t13;
        gm_trqfvmjtt4sij t14;
        gm_f_list_ir0h3tc_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_ld10_1;
        }
        F.l3 = t14;
        {
            for (;;) {
                void * t15 = gm_l0;
                gm_t9qkh0rsooc8d t16 = gm_l1;
                uint8_t t17 = gm_f_at_54906rm(t15, t16);
                uint8_t t18 = (uint8_t)!t17;
                if (!t18) {
                    goto gm_lb2;
                }
                void * t19 = gm_l0;
                uint8_t t20 = gm_f_at_eof_ebcpkv0(t19);
                uint8_t t21 = (uint8_t)!t20;
                if (!t21) {
                    goto gm_lb2;
                }
                {
                    void * t22 = gm_l0;
                    uint32_t t23 = gm_f_lo_fp82gt4(t22);
                    gm_l4 = t23;
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 72));
                    gm_l5 = t25;
                    void * t26 = gm_l0;
                    uint8_t t27 = gm_f_starts_block_like_8e0988t(t26);
                    gm_l6 = t27;
                    {
                        {
                            {
                                void * t28 = gm_l0;
                                gm_f_parse_elem_0jqgk59_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t28);
                                if (gm_unw.kind) {
                                    goto gm_ld10_1;
                                }
                            }
                            uint8_t t29 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                            if (!t29) {
                                goto gm_lb6;
                            }
                            {
                                memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l10) + 8), 144);
                            }
                            {
                                void * t30 = (void *)((uint8_t *)&F.l3);
                                gm_b0_1 t31 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t30, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)&F.l7)));
                                if (gm_unw.kind) {
                                    goto gm_ld10_1;
                                }
                            }
                            {
                                {
                                    void * t32 = gm_l0;
                                    gm_t9qkh0rsooc8d t33;
                                    GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)58ULL));
                                    uint8_t t34 = gm_f_eat_qmock9g(t32, t33);
                                    uint8_t t35 = (uint8_t)!t34;
                                    if (!t35) {
                                        goto gm_lb8;
                                    }
                                    void * t36 = gm_l0;
                                    gm_t9qkh0rsooc8d t37 = gm_l1;
                                    uint8_t t38 = gm_f_at_54906rm(t36, t37);
                                    uint8_t t39 = (uint8_t)!t38;
                                    if (!t39) {
                                        goto gm_lb8;
                                    }
                                    uint8_t t40 = gm_l6;
                                    if (t40) {
                                        void * t41 = gm_l0;
                                        uint8_t t42 = gm_f_after_brace_899jftv(t41);
                                        gm_l11 = t42;
                                    } else {
                                        gm_l11 = ((uint8_t)0);
                                    }
                                    uint8_t t43 = gm_l11;
                                    uint8_t t44 = (uint8_t)!t43;
                                    if (t44) {
                                        void * t45 = gm_l0;
                                        gm_t9qkh0rsooc8d t46 = gm_l1;
                                        gm_b0_1 t47 = gm_f_missing_semi_ovd1mee_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                                        if (gm_unw.kind) {
                                            goto gm_ld10_1;
                                        }
                                        void * t48 = gm_l0;
                                        void * t49 = gm_l0;
                                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)t49) + 72));
                                        gm_t9qkh0rsooc8d t51 = gm_l1;
                                        uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&t51) + 0));
                                        uint8_t t53 = (uint8_t)(!(t52 == ((uint8_t)67ULL)));
                                        gm_t9qkh0rsooc8d t54;
                                        GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)67ULL));
                                        gm_f_recover_from_mjv4u61(t48, t50, t53);
                                    } else {
                                        void * t55 = gm_l0;
                                        gm_t3fcbuehh3bs2 t56;
                                        gm_f_kind_k239kpg((void *)&t56, t55);
                                        uint8_t t57 = gm_f_continues_only_ukt38u7(&t56);
                                        if (t57) {
                                            void * t58 = gm_l0;
                                            gm_b0_1 t59 = gm_f_stray_operator_gmqs969_sso7d0d((void *)NULL, cx, NULL, t58);
                                            if (gm_unw.kind) {
                                                goto gm_ld10_1;
                                            }
                                            void * t60 = gm_l0;
                                            void * t61 = gm_l0;
                                            uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)t61) + 72));
                                            gm_t9qkh0rsooc8d t63 = gm_l1;
                                            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&t63) + 0));
                                            uint8_t t65 = (uint8_t)(!(t64 == ((uint8_t)67ULL)));
                                            gm_t9qkh0rsooc8d t66;
                                            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)67ULL));
                                            gm_f_recover_from_mjv4u61(t60, t62, t65);
                                        }
                                    }
                                    goto gm_lb7;
                                }
gm_lb8:;
                            }
gm_lb7:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        void * t67 = gm_l0;
                        uint64_t t68 = gm_l5;
                        gm_t9qkh0rsooc8d t69 = gm_l1;
                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&t69) + 0));
                        uint8_t t71 = (uint8_t)(!(t70 == ((uint8_t)67ULL)));
                        gm_t9qkh0rsooc8d t72;
                        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)67ULL));
                        gm_f_recover_from_mjv4u61(t67, t68, t71);
                        void * t73 = gm_l0;
                        uint32_t t74 = gm_l4;
                        gm_tl874t2atnlh3 t75 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t73, t74));
                        gm_l8 = t75;
                        {
                            void * t76 = (void *)((uint8_t *)&F.l3);
                            void * t77 = gm_l0;
                            uint32_t t78 = gm_f_next_id_a7upaf4(t77);
                            void * t79 = gm_l0;
                            gm_tl874t2atnlh3 t80 = gm_l8;
                            gm_t5si4verbkncp t81;
                            gm_f_error_expr_dhdi86k((void *)&t81, t79, GM_CONV(gm_cseahvg8v7p0vs, t80));
                            void * t82 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &t81);
                            if (gm_unw.kind) {
                                goto gm_ld10_1;
                            }
                            gm_tl874t2atnlh3 t83 = gm_l8;
                            gm_tafvjh6cpln4f t84;
                            memset(&t84, 0, sizeof t84);
                            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)2ULL));
                            GM_ST(void *, ((uint8_t *)&t84 + 8), t82);
                            gm_t3u9fpb8pe342 t85;
                            GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t85 + 140, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t78);
                            GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t85 + 8), t84);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t85 + 128), t83);
                            gm_b0_1 t86 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t76, &t85);
                            if (gm_unw.kind) {
                                goto gm_ld10_1;
                            }
                        }
                    }
gm_lb5:;
                    void * t87 = gm_l0;
                    uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)t87) + 72));
                    uint64_t t89 = gm_l5;
                    uint8_t t90 = ((t88 == t89));
                    if (t90) {
                        void * t91 = gm_l0;
                        gm_tm4pc0emhrv1g t92;
                        gm_f_bump_q2i40re((void *)&t92, t91);
                    }
                }
gm_lb4:;
            }
        }
gm_lb2:;
        gm_b16_8 t93 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_l9 = t93;
    }
    {
        void * t95 = gm_l0;
        gm_toh0ootodhjue t96 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t95) + 128), t96);
    }
    goto gm_ls97;
gm_ld10_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t99 = gm_l0;
        gm_toh0ootodhjue t100 = gm_l2;
        GM_ST(gm_toh0ootodhjue, (((uint8_t *)t99) + 128), t100);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls97:;
gm_lb1:;
    gm_b16_8 t101 = gm_l9;
    F.ret = t101;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_top_destructuring_d6r08d8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_top_destructuring_d6r08d8 F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tsb0jkvp3a17g gm_l4;
    void * t4 = gm_l0;
    gm_tl874t2atnlh3 t5 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t4));
    gm_l1 = t5;
    {
        void * t6 = gm_l0;
        gm_f_parse_pattern_binding_llafqnj((void *)&gm_l4, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l4) + 8), 128);
    }
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l2))[120] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)&F.l2) + 8) + 16), 64);
            }
            {
                gm_tv2uf4leil5hq t11 = GM_LD(gm_tv2uf4leil5hq, ((uint8_t *)&F.l3));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 0;
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), t11);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    gm_tl874t2atnlh3 t13 = gm_l1;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sb4luagqqd8ft));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(67));
    gm_b0_1 t15 = gm_f_fail_e5kqpus((void *)NULL, cx, NULL, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_parse_top_destructuring_d6r08d8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_top_destructuring_d6r08d8 F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    GM_STACK_CHECK(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tsb0jkvp3a17g gm_l4;
    void * t4 = gm_l0;
    gm_tl874t2atnlh3 t5 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t4));
    gm_l1 = t5;
    {
        void * t6 = gm_l0;
        gm_f_parse_pattern_binding_llafqnj_sso7d0d((void *)&gm_l4, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l4))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l4) + 8), 128);
    }
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&F.l2))[120] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)&F.l2) + 8) + 16), 64);
            }
            {
                gm_tv2uf4leil5hq t11 = GM_LD(gm_tv2uf4leil5hq, ((uint8_t *)&F.l3));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 0;
                GM_ST(gm_tv2uf4leil5hq, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), t11);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t12 = gm_l0;
    gm_tl874t2atnlh3 t13 = gm_l1;
    gm_b16_8 t14;
    GM_ST(void *, (uint8_t *)&t14, (void *)(gm_sb4luagqqd8ft));
    GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(67));
    gm_b0_1 t15 = gm_f_fail_e5kqpus_sso7d0d((void *)NULL, cx, NULL, t12, t13, t14);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&(*(gm_ta8qa3lgiolvh *)gm_out), 0, sizeof (*(gm_ta8qa3lgiolvh *)gm_out));
        ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_ta8qa3lgiolvh *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_parse_when_stmt_a9ra0gh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_when_stmt_a9ra0gh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* cond */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_toc4mrkn2e7o9 gm_l6;
    gm_t5q7g12jsm3oo gm_l7;
    gm_toc4mrkn2e7o9 gm_l8;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_head_expr_6sofdhn((void *)&gm_l5, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t8 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    {
        void * t9 = gm_l0;
        gm_f_parse_block_tpg3f1i((void *)&gm_l6, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 40);
    }
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    void * t11 = gm_l0;
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)6ULL));
    uint8_t t13 = gm_f_eat_kw_tvv0v3e(t11, t12);
    if (t13) {
        void * t14 = gm_l0;
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)29ULL));
        uint8_t t16 = gm_f_at_kw_p0r3sr9(t14, t15);
        if (t16) {
            {
                void * t17 = gm_l0;
                gm_f_parse_when_stmt_a9ra0gh((void *)&gm_l7, (void *)NULL, cx, NULL, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t18) {
            } else {
                memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
                ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t19 = gm_f_new_qlsqbft((void *)NULL, cx, NULL, &(*(gm_tt2g4r14evejs *)(((uint8_t *)&gm_l7) + 8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh5ac5o2472)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tapdr2ag17fh7 t20;
                memset(&t20, 0, sizeof t20);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t20 + 8), t19);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&F.l4), t20);
                ((uint8_t *)&F.l4)[48] = 1;
            }
        } else {
            {
                void * t21 = gm_l0;
                gm_f_parse_block_tpg3f1i((void *)&gm_l8, (void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t22) {
            } else {
                memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
                ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_t79rbdv4rafe5 t23 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l8) + 8));
                gm_tapdr2ag17fh7 t24;
                GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t24 + 8), t23);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&F.l4), t24);
                ((uint8_t *)&F.l4)[48] = 1;
            }
        }
    }
    {
        void * t25 = gm_l2;
        void * t26 = gm_l0;
        uint32_t t27 = gm_l1;
        gm_t79rbdv4rafe5 t28 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l3));
        gm_ttrm2ubqha4nn t29 = GM_LD(gm_ttrm2ubqha4nn, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t30 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t26, t27));
        gm_tt2g4r14evejs t31;
        GM_ST(uint32_t, (uint8_t *)&t31 + 116, 0);
        GM_ST(void *, ((uint8_t *)&t31 + 0), t25);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t31 + 8), t28);
        GM_ST(gm_ttrm2ubqha4nn, ((uint8_t *)&t31 + 48), t29);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t31 + 104), t30);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 0;
        GM_ST(gm_tt2g4r14evejs, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), t31);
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
inline __attribute__((aligned(4))) void gm_f_parse_when_stmt_a9ra0gh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_parse_when_stmt_a9ra0gh F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* start */
    void * gm_l2; /* cond */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5asan7c3lidi gm_l5;
    gm_toc4mrkn2e7o9 gm_l6;
    gm_t5q7g12jsm3oo gm_l7;
    gm_toc4mrkn2e7o9 gm_l8;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lo_fp82gt4(t2);
    gm_l1 = t3;
    {
        void * t4 = gm_l0;
        gm_tm4pc0emhrv1g t5;
        gm_f_bump_q2i40re((void *)&t5, t4);
    }
    {
        void * t6 = gm_l0;
        gm_f_parse_head_expr_6sofdhn_sso7d0d((void *)&gm_l5, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t7) {
    } else {
        memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t8 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l5) + 8)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l2 = t8;
    }
    {
        void * t9 = gm_l0;
        gm_f_parse_block_tpg3f1i_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
    if (t10) {
    } else {
        memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l6) + 8), 40);
    }
    {
        memset(&F.l4, 0, sizeof F.l4);
    }
    void * t11 = gm_l0;
    gm_t9qkh0rsooc8d t12;
    GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)6ULL));
    uint8_t t13 = gm_f_eat_kw_tvv0v3e(t11, t12);
    if (t13) {
        void * t14 = gm_l0;
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)29ULL));
        uint8_t t16 = gm_f_at_kw_p0r3sr9(t14, t15);
        if (t16) {
            {
                void * t17 = gm_l0;
                gm_f_parse_when_stmt_a9ra0gh_sso7d0d((void *)&gm_l7, (void *)NULL, cx, NULL, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
            if (t18) {
            } else {
                memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
                ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                void * t19 = gm_f_new_qlsqbft_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tt2g4r14evejs *)(((uint8_t *)&gm_l7) + 8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh5ac5o2472)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tapdr2ag17fh7 t20;
                memset(&t20, 0, sizeof t20);
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t20 + 8), t19);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&F.l4), t20);
                ((uint8_t *)&F.l4)[48] = 1;
            }
        } else {
            {
                void * t21 = gm_l0;
                gm_f_parse_block_tpg3f1i_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t21);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t22 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
            if (t22) {
            } else {
                memset(&(*(gm_t5q7g12jsm3oo *)gm_out), 0, sizeof (*(gm_t5q7g12jsm3oo *)gm_out));
                ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 1;
                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), GM_ZERO(gm_b0_1));
                goto gm_fdone;
            }
            {
                gm_t79rbdv4rafe5 t23 = GM_LD(gm_t79rbdv4rafe5, (((uint8_t *)&gm_l8) + 8));
                gm_tapdr2ag17fh7 t24;
                GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)0ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t24 + 8), t23);
                GM_ST(uint8_t, (uint8_t *)&F.l4 + 49, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l4 + 50, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l4 + 52, 0);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&F.l4), t24);
                ((uint8_t *)&F.l4)[48] = 1;
            }
        }
    }
    {
        void * t25 = gm_l2;
        void * t26 = gm_l0;
        uint32_t t27 = gm_l1;
        gm_t79rbdv4rafe5 t28 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l3));
        gm_ttrm2ubqha4nn t29 = GM_LD(gm_ttrm2ubqha4nn, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t30 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t26, t27));
        gm_tt2g4r14evejs t31;
        GM_ST(uint32_t, (uint8_t *)&t31 + 116, 0);
        GM_ST(void *, ((uint8_t *)&t31 + 0), t25);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t31 + 8), t28);
        GM_ST(gm_ttrm2ubqha4nn, ((uint8_t *)&t31 + 48), t29);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t31 + 104), t30);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out))[0] = 0;
        GM_ST(gm_tt2g4r14evejs, ((uint8_t *)&(*(gm_t5q7g12jsm3oo *)gm_out) + 8), t31);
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
__attribute__((aligned(4))) void gm_f_parse_while_gvp1mcm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_while_gvp1mcm F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    gm_tl874t2atnlh3 gm_l6; /* whole */
    GM_STACK_CHECK(&F, 2171u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tb74r8q5tp5pa gm_l13;
    gm_t9qkh0rsooc8d gm_l14;
    gm_toc4mrkn2e7o9 gm_l15;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t5 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t5;
            goto gm_lb1;
        }
gm_lb2:;
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_lo_fp82gt4(t6);
        gm_l3 = t7;
    }
gm_lb1:;
    {
        void * t8 = gm_l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        void * t10 = gm_l0;
        gm_f_parse_cond_seq_p18qrb0((void *)&gm_l13, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t11) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l13) + 8), 48);
    }
    void * t12 = gm_l0;
    gm_t9qkh0rsooc8d t13 = gm_f_reject_assign_after_cond_utj4j69((void *)NULL, cx, NULL, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t14) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t15 = gm_l0;
        gm_t1s75i08qtptd t16 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0((void *)&gm_l15, (void *)NULL, cx, NULL, t15, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l15) + 8), 40);
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
    uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
    if (t19) {
        gm_t1s75i08qtptd t20 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t08olq97rscn3 t21 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l4) + 16));
        gm_t79rbdv4rafe5 t22 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l5));
        gm_t43d6nbdfap6p t23;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t23 + 0), t20);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t23 + 40), t21);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t23 + 72), t22);
        gm_tafvjh6cpln4f t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)5ULL));
        GM_ST(gm_t43d6nbdfap6p, ((uint8_t *)&t24 + 8), t23);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    uint32_t t26 = gm_l3;
    gm_tl874t2atnlh3 t27 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t25, t26));
    gm_l6 = t27;
    {
        void * t28 = gm_l0;
        gm_t1s75i08qtptd t29;
        memset(&t29, 0, sizeof t29);
        gm_tchr52g0ema53 t30;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t30 + 0), t29);
        GM_ST(void *, ((uint8_t *)&t30 + 40), ((void *)0));
        gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 24));
        gm_tgred596vnmpr t32;
        GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t32 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t32 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t32 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)45ULL));
        GM_ST(gm_tchr52g0ema53, ((uint8_t *)&t32 + 8), t30);
        gm_tl874t2atnlh3 t33 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t31)));
        gm_f_mk_expr_53qj7nd((void *)&F.l7, t28, &t32, GM_CONV(gm_cseahvg8v7p0vs, t33));
    }
    {
        gm_trqfvmjtt4sij t34;
        gm_f_list_taqq58r((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t34;
    }
    {
        void * t35 = (void *)((uint8_t *)&F.l8);
        gm_t08olq97rscn3 t36 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l4) + 16));
        gm_t79rbdv4rafe5 t37 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l5));
        gm_tcuumjkg5eni6 t38;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t38 + 0), t36);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t38 + 32), t37);
        gm_b0_1 t39 = gm_f_push_0ie7e7i((void *)NULL, cx, NULL, t35, &t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t40 = gm_l0;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        void * t42 = gm_l0;
        gm_t79rbdv4rafe5 t43;
        gm_f_block_of_svjcjuv((void *)&t43, (void *)NULL, cx, NULL, t42, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttja7ii61nila t44;
        GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t44 + 8), t43);
        gm_t9t5bnrf784qu t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 52, 0);
        GM_ST(gm_ttja7ii61nila, ((uint8_t *)&t45), t44);
        ((uint8_t *)&t45)[48] = 1;
        gm_tl874t2atnlh3 t46 = gm_l6;
        gm_t99g4dkn8rrfb t47;
        GM_ST(uint32_t, (uint8_t *)&t47 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t41);
        GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t47 + 16), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47 + 72), t46);
        void * t48 = gm_f_new_ulodmu9((void *)NULL, cx, NULL, &t47, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksu360ln67n)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t49 = gm_l6;
        gm_tgred596vnmpr t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)39ULL));
        GM_ST(void *, ((uint8_t *)&t50 + 8), t48);
        gm_f_mk_expr_53qj7nd((void *)&F.l9, t40, &t50, GM_CONV(gm_cseahvg8v7p0vs, t49));
    }
    {
        void * t51 = gm_l0;
        void * t52 = gm_l0;
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_t5si4verbkncp t54;
        gm_f_wrap_prefix_1ubklhi((void *)&t54, (void *)NULL, cx, NULL, t52, t53, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l9)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_block_of_svjcjuv((void *)&F.l10, (void *)NULL, cx, NULL, t51, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t55 = gm_l0;
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l4) + 16) + 16));
        gm_tgred596vnmpr t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, ((uint8_t *)&t57 + 8), ((uint8_t)1));
        gm_tl874t2atnlh3 t58 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t56)));
        gm_f_mk_expr_53qj7nd((void *)&F.l11, t55, &t57, GM_CONV(gm_cseahvg8v7p0vs, t58));
    }
    {
        gm_trqfvmjtt4sij t59;
        gm_f_list_v5d1o9b((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t59;
    }
    {
        void * t60 = (void *)((uint8_t *)&F.l12);
        void * t61 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l11)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdbtfpmsagqs6 t62;
        memset(&t62, 0, sizeof t62);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t62 + 8), t61);
        gm_b0_1 t63 = gm_f_push_eb7kbhp((void *)NULL, cx, NULL, t60, &t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 80));
        gm_t08olq97rscn3 t66;
        GM_ST(uint32_t, (uint8_t *)&t66 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t64);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 16), t65);
        gm_t1s75i08qtptd t67 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t68 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l10));
        gm_t43d6nbdfap6p t69;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t69 + 0), t67);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t69 + 40), t66);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t69 + 72), t68);
        gm_tafvjh6cpln4f t70;
        GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)5ULL));
        GM_ST(gm_t43d6nbdfap6p, ((uint8_t *)&t70 + 8), t69);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t70);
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
__attribute__((aligned(4))) void gm_f_parse_while_gvp1mcm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_while_gvp1mcm F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    gm_tl874t2atnlh3 gm_l6; /* whole */
    GM_STACK_CHECK(&F, 2171u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_tb74r8q5tp5pa gm_l13;
    gm_t9qkh0rsooc8d gm_l14;
    gm_toc4mrkn2e7o9 gm_l15;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t5 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t5;
            goto gm_lb1;
        }
gm_lb2:;
        void * t6 = gm_l0;
        uint32_t t7 = gm_f_lo_fp82gt4(t6);
        gm_l3 = t7;
    }
gm_lb1:;
    {
        void * t8 = gm_l0;
        gm_tm4pc0emhrv1g t9;
        gm_f_bump_q2i40re((void *)&t9, t8);
    }
    {
        void * t10 = gm_l0;
        gm_f_parse_cond_seq_p18qrb0_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l13))[0] != 0);
    if (t11) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l13) + 8), 48);
    }
    void * t12 = gm_l0;
    gm_t9qkh0rsooc8d t13 = gm_f_reject_assign_after_cond_utj4j69_sso7d0d((void *)NULL, cx, NULL, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t13;
    uint8_t t14 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
    if (t14) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        void * t15 = gm_l0;
        gm_t1s75i08qtptd t16 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t15, &t16);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
    if (t17) {
    } else {
        memset(&(*(gm_t2r7ck70p94ua *)gm_out), 0, sizeof (*(gm_t2r7ck70p94ua *)gm_out));
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l15) + 8), 40);
    }
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
    uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
    if (t19) {
        gm_t1s75i08qtptd t20 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t08olq97rscn3 t21 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l4) + 16));
        gm_t79rbdv4rafe5 t22 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l5));
        gm_t43d6nbdfap6p t23;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t23 + 0), t20);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t23 + 40), t21);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t23 + 72), t22);
        gm_tafvjh6cpln4f t24;
        GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)5ULL));
        GM_ST(gm_t43d6nbdfap6p, ((uint8_t *)&t24 + 8), t23);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t24);
        goto gm_fdone;
    }
    void * t25 = gm_l0;
    uint32_t t26 = gm_l3;
    gm_tl874t2atnlh3 t27 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t25, t26));
    gm_l6 = t27;
    {
        void * t28 = gm_l0;
        gm_t1s75i08qtptd t29;
        memset(&t29, 0, sizeof t29);
        gm_tchr52g0ema53 t30;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t30 + 0), t29);
        GM_ST(void *, ((uint8_t *)&t30 + 40), ((void *)0));
        gm_tl874t2atnlh3 t31 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l5) + 24));
        gm_tgred596vnmpr t32;
        GM_ST(uint8_t, (uint8_t *)&t32 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t32 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t32 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t32 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t32 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)45ULL));
        GM_ST(gm_tchr52g0ema53, ((uint8_t *)&t32 + 8), t30);
        gm_tl874t2atnlh3 t33 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t31)));
        gm_f_mk_expr_53qj7nd((void *)&F.l7, t28, &t32, GM_CONV(gm_cseahvg8v7p0vs, t33));
    }
    {
        gm_trqfvmjtt4sij t34;
        gm_f_list_taqq58r_sso7d0d((void *)&t34, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t34;
    }
    {
        void * t35 = (void *)((uint8_t *)&F.l8);
        gm_t08olq97rscn3 t36 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l4) + 16));
        gm_t79rbdv4rafe5 t37 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l5));
        gm_tcuumjkg5eni6 t38;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t38 + 0), t36);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t38 + 32), t37);
        gm_b0_1 t39 = gm_f_push_0ie7e7i_sso7d0d((void *)NULL, cx, NULL, t35, &t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t40 = gm_l0;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        void * t42 = gm_l0;
        gm_t79rbdv4rafe5 t43;
        gm_f_block_of_svjcjuv_sso7d0d((void *)&t43, (void *)NULL, cx, NULL, t42, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ttja7ii61nila t44;
        GM_ST(uint8_t, (uint8_t *)&t44 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t44 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t44 + 8), t43);
        gm_t9t5bnrf784qu t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 52, 0);
        GM_ST(gm_ttja7ii61nila, ((uint8_t *)&t45), t44);
        ((uint8_t *)&t45)[48] = 1;
        gm_tl874t2atnlh3 t46 = gm_l6;
        gm_t99g4dkn8rrfb t47;
        GM_ST(uint32_t, (uint8_t *)&t47 + 84, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t47 + 0), t41);
        GM_ST(gm_t9t5bnrf784qu, ((uint8_t *)&t47 + 16), t45);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47 + 72), t46);
        void * t48 = gm_f_new_ulodmu9_sso7d0d((void *)NULL, cx, NULL, &t47, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ksu360ln67n)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t49 = gm_l6;
        gm_tgred596vnmpr t50;
        memset(&t50, 0, sizeof t50);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)39ULL));
        GM_ST(void *, ((uint8_t *)&t50 + 8), t48);
        gm_f_mk_expr_53qj7nd((void *)&F.l9, t40, &t50, GM_CONV(gm_cseahvg8v7p0vs, t49));
    }
    {
        void * t51 = gm_l0;
        void * t52 = gm_l0;
        gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_t5si4verbkncp t54;
        gm_f_wrap_prefix_1ubklhi_sso7d0d((void *)&t54, (void *)NULL, cx, NULL, t52, t53, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l9)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_block_of_svjcjuv_sso7d0d((void *)&F.l10, (void *)NULL, cx, NULL, t51, &t54);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t55 = gm_l0;
        gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l4) + 16) + 16));
        gm_tgred596vnmpr t57;
        memset(&t57, 0, sizeof t57);
        GM_ST(uint8_t, ((uint8_t *)&t57 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, ((uint8_t *)&t57 + 8), ((uint8_t)1));
        gm_tl874t2atnlh3 t58 = GM_CONV(gm_tl874t2atnlh3, gm_f_shrink_to_lo_iok07dh(GM_CONV(gm_cseahvg8v7p0vs, t56)));
        gm_f_mk_expr_53qj7nd((void *)&F.l11, t55, &t57, GM_CONV(gm_cseahvg8v7p0vs, t58));
    }
    {
        gm_trqfvmjtt4sij t59;
        gm_f_list_v5d1o9b_sso7d0d((void *)&t59, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l12 = t59;
    }
    {
        void * t60 = (void *)((uint8_t *)&F.l12);
        void * t61 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l11)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tdbtfpmsagqs6 t62;
        memset(&t62, 0, sizeof t62);
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)1ULL));
        GM_ST(void *, ((uint8_t *)&t62 + 8), t61);
        gm_b0_1 t63 = gm_f_push_eb7kbhp_sso7d0d((void *)NULL, cx, NULL, t60, &t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
        gm_tl874t2atnlh3 t65 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l11) + 80));
        gm_t08olq97rscn3 t66;
        GM_ST(uint32_t, (uint8_t *)&t66 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t66 + 0), t64);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 16), t65);
        gm_t1s75i08qtptd t67 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t68 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l10));
        gm_t43d6nbdfap6p t69;
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t69 + 0), t67);
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t69 + 40), t66);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t69 + 72), t68);
        gm_tafvjh6cpln4f t70;
        GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)5ULL));
        GM_ST(gm_t43d6nbdfap6p, ((uint8_t *)&t70 + 8), t69);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out))[0] = 0;
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&(*(gm_t2r7ck70p94ua *)gm_out) + 8), t70);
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
inline __attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_with_hlmj8pt F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    void * gm_l6; /* on */
    gm_tl874t2atnlh3 gm_l8; /* whole */
    GM_STACK_CHECK(&F, 1185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_thk954m1ol1ig gm_l9;
    gm_t5asan7c3lidi gm_l10;
    gm_t5asan7c3lidi gm_l11;
    gm_toc4mrkn2e7o9 gm_l12;
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        void * t9 = gm_l0;
        uint32_t t10 = gm_f_lo_fp82gt4(t9);
        gm_l3 = t10;
    }
gm_lb1:;
    {
        void * t11 = gm_l0;
        gm_tm4pc0emhrv1g t12;
        gm_f_bump_q2i40re((void *)&t12, t11);
    }
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_vp1djv1((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t13;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_d51qs68((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb3;
            }
            {
                {
                    void * t15 = (void *)((uint8_t *)&F.l5);
                    void * t16 = gm_l0;
                    gm_f_parse_installs_opt_id008ej((void *)&gm_l9, (void *)NULL, cx, NULL, t16);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t17) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t18 = gm_f_push_sp4rdql((void *)NULL, cx, NULL, t15, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&gm_l9) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t19 = (void *)((uint8_t *)&F.l4);
                    void * t20 = gm_l0;
                    gm_f_parse_head_expr_6sofdhn((void *)&gm_l10, (void *)NULL, cx, NULL, t20);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                    if (t21) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t22 = gm_f_push_d943vgp((void *)NULL, cx, NULL, t19, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l10) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t23 = gm_l0;
                gm_t9qkh0rsooc8d t24;
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)57ULL));
                uint8_t t25 = gm_f_eat_qmock9g(t23, t24);
                uint8_t t26 = (uint8_t)!t25;
                if (t26) {
                    goto gm_lb3;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_l6 = ((void *)0);
    void * t27 = gm_l0;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sdl8mgtvebfcs));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
    uint8_t t29 = gm_f_at_word_18dnh5f(t27, t28);
    if (t29) {
        {
            void * t30 = gm_l0;
            gm_tm4pc0emhrv1g t31;
            gm_f_bump_q2i40re((void *)&t31, t30);
        }
        {
            void * t32 = gm_l0;
            gm_f_parse_head_expr_6sofdhn((void *)&gm_l11, (void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
        if (t33) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t34 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l11) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t34;
        }
    }
    {
        void * t35 = gm_l0;
        gm_t1s75i08qtptd t36 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0((void *)&gm_l12, (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t37) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l12) + 8), 40);
    }
    void * t38 = gm_l0;
    uint32_t t39 = gm_l3;
    gm_tl874t2atnlh3 t40 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t38, t39));
    gm_l8 = t40;
    {
        void * t41 = gm_l0;
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        void * t44 = gm_l6;
        gm_tl874t2atnlh3 t45 = gm_l8;
        gm_t1s75i08qtptd t46 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t47 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l7));
        gm_t7tp6v3a0729r t48;
        GM_ST(uint32_t, (uint8_t *)&t48 + 132, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t48 + 0), t46);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 40), t42);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 56), t43);
        GM_ST(void *, ((uint8_t *)&t48 + 72), t44);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t48 + 80), t47);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t48 + 120), t45);
        void * t49 = gm_f_new_7hdc0s2((void *)NULL, cx, NULL, &t48, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kqg9ikmft3b)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t50 = gm_l8;
        gm_tgred596vnmpr t51;
        memset(&t51, 0, sizeof t51);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)41ULL));
        GM_ST(void *, ((uint8_t *)&t51 + 8), t49);
        gm_t5si4verbkncp t52;
        gm_f_mk_expr_53qj7nd((void *)&t52, t41, &t51, GM_CONV(gm_cseahvg8v7p0vs, t50));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t52);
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
inline __attribute__((aligned(4))) void gm_f_parse_with_hlmj8pt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_parse_with_hlmj8pt F;
    void * gm_l0; /* p */
    gm_t08olq97rscn3 gm_l2; /* l */
    uint32_t gm_l3; /* start */
    void * gm_l6; /* on */
    gm_tl874t2atnlh3 gm_l8; /* whole */
    GM_STACK_CHECK(&F, 1185u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_thk954m1ol1ig gm_l9;
    gm_t5asan7c3lidi gm_l10;
    gm_t5asan7c3lidi gm_l11;
    gm_toc4mrkn2e7o9 gm_l12;
    {
        {
            uint8_t t7 = (uint8_t)((((uint8_t *)&F.l1))[32] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 32);
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)&gm_l2) + 16) + 4));
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        void * t9 = gm_l0;
        uint32_t t10 = gm_f_lo_fp82gt4(t9);
        gm_l3 = t10;
    }
gm_lb1:;
    {
        void * t11 = gm_l0;
        gm_tm4pc0emhrv1g t12;
        gm_f_bump_q2i40re((void *)&t12, t11);
    }
    {
        gm_trqfvmjtt4sij t13;
        gm_f_list_vp1djv1_sso7d0d((void *)&t13, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t13;
    }
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_d51qs68_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t14;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb3;
            }
            {
                {
                    void * t15 = (void *)((uint8_t *)&F.l5);
                    void * t16 = gm_l0;
                    gm_f_parse_installs_opt_id008ej_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t16);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t17 = (uint8_t)!((((uint8_t *)&gm_l9))[0] != 0);
                    if (t17) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t18 = gm_f_push_sp4rdql_sso7d0d((void *)NULL, cx, NULL, t15, &(*(gm_th2lqbo77pvsc *)(((uint8_t *)&gm_l9) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t19 = (void *)((uint8_t *)&F.l4);
                    void * t20 = gm_l0;
                    gm_f_parse_head_expr_6sofdhn_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t20);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t21 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
                    if (t21) {
                    } else {
                        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
                        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    gm_b0_1 t22 = gm_f_push_d943vgp_sso7d0d((void *)NULL, cx, NULL, t19, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l10) + 8)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t23 = gm_l0;
                gm_t9qkh0rsooc8d t24;
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)57ULL));
                uint8_t t25 = gm_f_eat_qmock9g(t23, t24);
                uint8_t t26 = (uint8_t)!t25;
                if (t26) {
                    goto gm_lb3;
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    gm_l6 = ((void *)0);
    void * t27 = gm_l0;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sdl8mgtvebfcs));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(2));
    uint8_t t29 = gm_f_at_word_18dnh5f(t27, t28);
    if (t29) {
        {
            void * t30 = gm_l0;
            gm_tm4pc0emhrv1g t31;
            gm_f_bump_q2i40re((void *)&t31, t30);
        }
        {
            void * t32 = gm_l0;
            gm_f_parse_head_expr_6sofdhn_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t33 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
        if (t33) {
        } else {
            memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
            ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
            goto gm_fdone;
        }
        {
            void * t34 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)(((uint8_t *)&gm_l11) + 8)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t34;
        }
    }
    {
        void * t35 = gm_l0;
        gm_t1s75i08qtptd t36 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_f_parse_labeled_block_s1cpmi0_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t35, &t36);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t37 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
    if (t37) {
    } else {
        memset(&(*(gm_t5asan7c3lidi *)gm_out), 0, sizeof (*(gm_t5asan7c3lidi *)gm_out));
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 1;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), GM_ZERO(gm_b0_1));
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l7), (((uint8_t *)&gm_l12) + 8), 40);
    }
    void * t38 = gm_l0;
    uint32_t t39 = gm_l3;
    gm_tl874t2atnlh3 t40 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_from_1sqap0o(t38, t39));
    gm_l8 = t40;
    {
        void * t41 = gm_l0;
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        void * t44 = gm_l6;
        gm_tl874t2atnlh3 t45 = gm_l8;
        gm_t1s75i08qtptd t46 = GM_LD(gm_t1s75i08qtptd, ((uint8_t *)&F.l1));
        gm_t79rbdv4rafe5 t47 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l7));
        gm_t7tp6v3a0729r t48;
        GM_ST(uint32_t, (uint8_t *)&t48 + 132, 0);
        GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t48 + 0), t46);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 40), t42);
        GM_ST(gm_b16_8, ((uint8_t *)&t48 + 56), t43);
        GM_ST(void *, ((uint8_t *)&t48 + 72), t44);
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t48 + 80), t47);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t48 + 120), t45);
        void * t49 = gm_f_new_7hdc0s2_sso7d0d((void *)NULL, cx, NULL, &t48, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kqg9ikmft3b)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t50 = gm_l8;
        gm_tgred596vnmpr t51;
        memset(&t51, 0, sizeof t51);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)41ULL));
        GM_ST(void *, ((uint8_t *)&t51 + 8), t49);
        gm_t5si4verbkncp t52;
        gm_f_mk_expr_53qj7nd((void *)&t52, t41, &t51, GM_CONV(gm_cseahvg8v7p0vs, t50));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out))[0] = 0;
        GM_ST(gm_t5si4verbkncp, ((uint8_t *)&(*(gm_t5asan7c3lidi *)gm_out) + 8), t52);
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
__attribute__((aligned(4))) uint8_t gm_f_pattern_binds_ahead_o32bumc(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pattern_binds_ahead_o32bumc F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* depth */
    uint8_t gm_l2; /* tests */
    uint8_t gm_l3; /* after_name */
    uint64_t gm_l4; /* i */
    gm_t9qkh0rsooc8d gm_l5; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 774u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    {
        gm_l1 = ((uint64_t)0ULL);
        gm_l2 = ((uint8_t)0);
        gm_l3 = ((uint8_t)0);
        void * t56 = gm_l0;
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 72));
        gm_l4 = t57;
        {
            for (;;) {
                {
                    uint64_t t58 = gm_l4;
                    void * t59 = gm_l0;
                    uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t59) + 8) + 8));
                    uint8_t t61 = (t58 < t60);
                    if (!t61) {
                        goto gm_lb1;
                    }
                    {
                        {
                            void * t62 = gm_l0;
                            void * t63 = GM_LD(void *, (((uint8_t *)t62) + 8));
                            uint64_t t64 = GM_LD(uint64_t, ((((uint8_t *)t62) + 8) + 8));
                            uint64_t t65 = gm_l4;
                            if ((uintptr_t)t65 >= (uintptr_t)(t64)) gm_trap_index((uintptr_t)t65, t64, gm_srcp33bek143l58, 578, 15);
                            {
                                {
                                    uint8_t t66 = GM_LD(uint8_t, ((((uint8_t *)t63) + (uintptr_t)t65 * 48) + 0));
                                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)8ULL));
                                    if (!t67) {
                                        goto gm_lb5;
                                    }
                                    gm_t9qkh0rsooc8d t68 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t63) + (uintptr_t)t65 * 48) + 8));
                                    gm_l5 = t68;
                                    {
                                        {
                                            {
                                                {
                                                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)62ULL));
                                                    if (!t70) {
                                                        goto gm_lb9;
                                                    }
                                                    goto gm_lb8;
                                                }
gm_lb9:;
                                                {
                                                    uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t72 = (uint8_t)(t71 == ((uint8_t)64ULL));
                                                    if (!t72) {
                                                        goto gm_lb10;
                                                    }
                                                    goto gm_lb8;
                                                }
gm_lb10:;
                                                goto gm_lb7;
                                            }
gm_lb8:;
                                            uint64_t t73 = gm_l1;
                                            uint64_t r74; bool o75 = __builtin_add_overflow(t73, ((uint64_t)1ULL), &r74);
                                            if (o75) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 580, 43);
                                            uint64_t t76 = r74;
                                            gm_l1 = t76;
                                            goto gm_lb6;
                                        }
gm_lb7:;
                                        {
                                            {
                                                {
                                                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)63ULL));
                                                    if (!t78) {
                                                        goto gm_lb13;
                                                    }
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                {
                                                    uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)65ULL));
                                                    if (!t80) {
                                                        goto gm_lb14;
                                                    }
                                                    goto gm_lb12;
                                                }
gm_lb14:;
                                                goto gm_lb11;
                                            }
gm_lb12:;
                                            uint64_t t81 = gm_l1;
                                            uint8_t t82 = ((t81 == ((uint64_t)0ULL)));
                                            if (t82) {
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
                                            uint64_t t83 = gm_l1;
                                            uint64_t x86 = t83;
                                            uint64_t r84 = (uint64_t)(x86 - ((uint64_t)1ULL)); bool o85 = r84 > x86;
                                            if (o85) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 583, 21);
                                            uint64_t t87 = r84;
                                            gm_l1 = t87;
                                            goto gm_lb6;
                                        }
gm_lb11:;
                                        {
                                            {
                                                {
                                                    uint8_t t88 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t89 = (uint8_t)(t88 == ((uint8_t)66ULL));
                                                    if (!t89) {
                                                        goto gm_lb17;
                                                    }
                                                    goto gm_lb16;
                                                }
gm_lb17:;
                                                {
                                                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)67ULL));
                                                    if (!t91) {
                                                        goto gm_lb18;
                                                    }
                                                    goto gm_lb16;
                                                }
gm_lb18:;
                                                goto gm_lb15;
                                            }
gm_lb16:;
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
gm_lb15:;
                                        {
                                            {
                                                {
                                                    uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t93 = (uint8_t)(t92 == ((uint8_t)55ULL));
                                                    if (!t93) {
                                                        goto gm_lb21;
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb21:;
                                                {
                                                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)54ULL));
                                                    if (!t95) {
                                                        goto gm_lb22;
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb22:;
                                                {
                                                    uint8_t t96 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t97 = (uint8_t)(t96 == ((uint8_t)56ULL));
                                                    if (!t97) {
                                                        goto gm_lb23;
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb23:;
                                                goto gm_lb19;
                                            }
gm_lb20:;
                                            uint64_t t98 = gm_l1;
                                            uint8_t t99 = ((t98 == ((uint64_t)0ULL)));
                                            if (t99) {
                                                F.ret = ((uint8_t)1);
                                                goto gm_fret;
                                            }
                                            goto gm_lb6;
                                        }
gm_lb19:;
                                        {
                                            uint8_t t100 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                            uint8_t t101 = (uint8_t)(t100 == ((uint8_t)22ULL));
                                            if (!t101) {
                                                goto gm_lb24;
                                            }
                                            uint64_t t102 = gm_l1;
                                            uint8_t t103 = ((t102 == ((uint64_t)0ULL)));
                                            if (t103) {
                                                uint8_t t104 = gm_l2;
                                                F.ret = t104;
                                                goto gm_fret;
                                            }
                                            goto gm_lb6;
                                        }
gm_lb24:;
                                        {
                                            {
                                                {
                                                    uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t106 = (uint8_t)(t105 == ((uint8_t)58ULL));
                                                    if (!t106) {
                                                        goto gm_lb27;
                                                    }
                                                    goto gm_lb26;
                                                }
gm_lb27:;
                                                {
                                                    uint8_t t107 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t108 = (uint8_t)(t107 == ((uint8_t)57ULL));
                                                    if (!t108) {
                                                        goto gm_lb28;
                                                    }
                                                    goto gm_lb26;
                                                }
gm_lb28:;
                                                {
                                                    uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                                    uint8_t t110 = (uint8_t)(t109 == ((uint8_t)60ULL));
                                                    if (!t110) {
                                                        goto gm_lb29;
                                                    }
                                                    goto gm_lb26;
                                                }
gm_lb29:;
                                                goto gm_lb25;
                                            }
gm_lb26:;
                                            uint64_t t111 = gm_l1;
                                            uint8_t t112 = ((t111 == ((uint64_t)0ULL)));
                                            if (t112) {
                                                F.ret = ((uint8_t)0);
                                                goto gm_fret;
                                            }
                                            goto gm_lb6;
                                        }
gm_lb25:;
                                        {
                                            goto gm_lb6;
                                        }
gm_lb30:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 579, 26);
                                    }
gm_lb6:;
                                    goto gm_lb4;
                                }
gm_lb5:;
                                {
                                    uint8_t t113 = GM_LD(uint8_t, ((((uint8_t *)t63) + (uintptr_t)t65 * 48) + 0));
                                    uint8_t t114 = (uint8_t)(t113 == ((uint8_t)9ULL));
                                    if (!t114) {
                                        goto gm_lb31;
                                    }
                                    F.ret = ((uint8_t)0);
                                    goto gm_fret;
                                }
gm_lb31:;
                                {
                                    goto gm_lb4;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 578, 9);
                            }
gm_lb4:;
                        }
                        {
                            void * t115 = gm_l0;
                            void * t116 = GM_LD(void *, (((uint8_t *)t115) + 8));
                            uint64_t t117 = GM_LD(uint64_t, ((((uint8_t *)t115) + 8) + 8));
                            uint64_t t118 = gm_l4;
                            if ((uintptr_t)t118 >= (uintptr_t)(t117)) gm_trap_index((uintptr_t)t118, t117, gm_srcp33bek143l58, 595, 15);
                            {
                                {
                                    uint8_t t119 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                    uint8_t t120 = (uint8_t)(t119 == ((uint8_t)8ULL));
                                    if (!t120) {
                                        goto gm_lb34;
                                    }
                                    uint8_t t121 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                    uint8_t t122 = (uint8_t)(t121 == ((uint8_t)62ULL));
                                    if (!t122) {
                                        goto gm_lb34;
                                    }
                                    uint8_t t123 = gm_l2;
                                    if (t123) {
                                        gm_l6 = ((uint8_t)1);
                                    } else {
                                        uint8_t t124 = gm_l3;
                                        gm_l6 = t124;
                                    }
                                    uint8_t t125 = gm_l6;
                                    gm_l2 = t125;
                                    goto gm_lb33;
                                }
gm_lb34:;
                                {
                                    uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)8ULL));
                                    if (!t127) {
                                        goto gm_lb35;
                                    }
                                    uint8_t t128 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                    uint8_t t129 = (uint8_t)(t128 == ((uint8_t)59ULL));
                                    if (!t129) {
                                        goto gm_lb35;
                                    }
                                    uint8_t t130 = gm_l2;
                                    if (t130) {
                                        gm_l8 = ((uint8_t)1);
                                    } else {
                                        uint64_t t131 = gm_l4;
                                        void * t132 = gm_l0;
                                        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)t132) + 72));
                                        uint8_t t134 = ((t131 == t133));
                                        gm_l8 = t134;
                                    }
                                    uint8_t t135 = gm_l8;
                                    if (t135) {
                                        gm_l7 = ((uint8_t)1);
                                    } else {
                                        void * t136 = gm_l0;
                                        void * t137 = GM_LD(void *, (((uint8_t *)t136) + 8));
                                        uint64_t t138 = GM_LD(uint64_t, ((((uint8_t *)t136) + 8) + 8));
                                        uint64_t t139 = gm_l4;
                                        uint64_t x142 = t139;
                                        uint64_t r140 = (uint64_t)(x142 - ((uint64_t)1ULL)); bool o141 = r140 > x142;
                                        if (o141) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 597, 69);
                                        uint64_t t143 = r140;
                                        if ((uintptr_t)t143 >= (uintptr_t)(t138)) gm_trap_index((uintptr_t)t143, t138, gm_srcp33bek143l58, 597, 62);
                                        gm_t9qkh0rsooc8d t144;
                                        GM_ST(uint8_t, ((uint8_t *)&t144 + 0), ((uint8_t)62ULL));
                                        gm_t9qkh0rsooc8d t145;
                                        GM_ST(uint8_t, ((uint8_t *)&t145 + 0), ((uint8_t)57ULL));
                                        gm_t9qkh0rsooc8d t146;
                                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)56ULL));
                                        gm_t3fcbuehh3bs2 t147;
                                        GM_ST(uint8_t, (uint8_t *)&t147 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t147 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t147 + 4, 0);
                                        GM_ST(uint8_t, (uint8_t *)&t147 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t147 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t147 + 12, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t147 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t147 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)8ULL));
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t147 + 8), t144);
                                        gm_t3fcbuehh3bs2 t148;
                                        GM_ST(uint8_t, (uint8_t *)&t148 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t148 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t148 + 4, 0);
                                        GM_ST(uint8_t, (uint8_t *)&t148 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t148 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t148 + 12, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t148 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t148 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)8ULL));
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t148 + 8), t145);
                                        gm_t3fcbuehh3bs2 t149;
                                        GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t149 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t149 + 4, 0);
                                        GM_ST(uint8_t, (uint8_t *)&t149 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t149 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t149 + 12, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t149 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t149 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)8ULL));
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t149 + 8), t146);
                                        gm_t41cj6gvba3r8 t150;
                                        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t150 + 0), t147);
                                        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t150 + 32), t148);
                                        GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t150 + 64), t149);
                                        gm_t3fcbuehh3bs2 t151 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t137) + (uintptr_t)t143 * 48));
                                        uint8_t t152 = 0;
                                        if (gm_eqt7ftn1841u(((uint8_t *)&t150) + 0, ((uint8_t *)&t151))) t152 = 1;
                                        if (gm_eqt7ftn1841u(((uint8_t *)&t150) + 32, ((uint8_t *)&t151))) t152 = 1;
                                        if (gm_eqt7ftn1841u(((uint8_t *)&t150) + 64, ((uint8_t *)&t151))) t152 = 1;
                                        uint8_t t153 = (uint8_t)(t152);
                                        gm_l7 = t153;
                                    }
                                    uint8_t t154 = gm_l7;
                                    gm_l2 = t154;
                                    goto gm_lb33;
                                }
gm_lb35:;
                                {
                                    {
                                        {
                                            uint8_t t155 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t156 = (uint8_t)(t155 == ((uint8_t)8ULL));
                                            if (!t156) {
                                                goto gm_lb38;
                                            }
                                            uint8_t t157 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t158 = (uint8_t)(t157 == ((uint8_t)45ULL));
                                            if (!t158) {
                                                goto gm_lb38;
                                            }
                                            goto gm_lb37;
                                        }
gm_lb38:;
                                        {
                                            uint8_t t159 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t160 = (uint8_t)(t159 == ((uint8_t)8ULL));
                                            if (!t160) {
                                                goto gm_lb39;
                                            }
                                            uint8_t t161 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t162 = (uint8_t)(t161 == ((uint8_t)46ULL));
                                            if (!t162) {
                                                goto gm_lb39;
                                            }
                                            goto gm_lb37;
                                        }
gm_lb39:;
                                        {
                                            uint8_t t163 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)8ULL));
                                            if (!t164) {
                                                goto gm_lb40;
                                            }
                                            uint8_t t165 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t166 = (uint8_t)(t165 == ((uint8_t)1ULL));
                                            if (!t166) {
                                                goto gm_lb40;
                                            }
                                            goto gm_lb37;
                                        }
gm_lb40:;
                                        {
                                            uint8_t t167 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t168 = (uint8_t)(t167 == ((uint8_t)8ULL));
                                            if (!t168) {
                                                goto gm_lb41;
                                            }
                                            uint8_t t169 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t170 = (uint8_t)(t169 == ((uint8_t)50ULL));
                                            if (!t170) {
                                                goto gm_lb41;
                                            }
                                            goto gm_lb37;
                                        }
gm_lb41:;
                                        {
                                            uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t172 = (uint8_t)(t171 == ((uint8_t)8ULL));
                                            if (!t172) {
                                                goto gm_lb42;
                                            }
                                            uint8_t t173 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t174 = (uint8_t)(t173 == ((uint8_t)51ULL));
                                            if (!t174) {
                                                goto gm_lb42;
                                            }
                                            goto gm_lb37;
                                        }
gm_lb42:;
                                        goto gm_lb36;
                                    }
gm_lb37:;
                                    gm_l2 = ((uint8_t)1);
                                    goto gm_lb33;
                                }
gm_lb36:;
                                {
                                    {
                                        {
                                            uint8_t t175 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t176 = (uint8_t)(t175 == ((uint8_t)5ULL));
                                            if (!t176) {
                                                goto gm_lb45;
                                            }
                                            goto gm_lb44;
                                        }
gm_lb45:;
                                        {
                                            uint8_t t177 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t178 = (uint8_t)(t177 == ((uint8_t)4ULL));
                                            if (!t178) {
                                                goto gm_lb46;
                                            }
                                            goto gm_lb44;
                                        }
gm_lb46:;
                                        {
                                            uint8_t t179 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t180 = (uint8_t)(t179 == ((uint8_t)2ULL));
                                            if (!t180) {
                                                goto gm_lb47;
                                            }
                                            uint8_t t181 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t182 = (uint8_t)(t181 == ((uint8_t)19ULL));
                                            if (!t182) {
                                                goto gm_lb47;
                                            }
                                            goto gm_lb44;
                                        }
gm_lb47:;
                                        {
                                            uint8_t t183 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t184 = (uint8_t)(t183 == ((uint8_t)2ULL));
                                            if (!t184) {
                                                goto gm_lb48;
                                            }
                                            uint8_t t185 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t186 = (uint8_t)(t185 == ((uint8_t)25ULL));
                                            if (!t186) {
                                                goto gm_lb48;
                                            }
                                            goto gm_lb44;
                                        }
gm_lb48:;
                                        {
                                            uint8_t t187 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                            uint8_t t188 = (uint8_t)(t187 == ((uint8_t)2ULL));
                                            if (!t188) {
                                                goto gm_lb49;
                                            }
                                            uint8_t t189 = GM_LD(uint8_t, (((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 8) + 0));
                                            uint8_t t190 = (uint8_t)(t189 == ((uint8_t)10ULL));
                                            if (!t190) {
                                                goto gm_lb49;
                                            }
                                            goto gm_lb44;
                                        }
gm_lb49:;
                                        goto gm_lb43;
                                    }
gm_lb44:;
                                    gm_l2 = ((uint8_t)1);
                                    goto gm_lb33;
                                }
gm_lb43:;
                                {
                                    uint8_t t191 = GM_LD(uint8_t, ((((uint8_t *)t116) + (uintptr_t)t118 * 48) + 0));
                                    uint8_t t192 = (uint8_t)(t191 == ((uint8_t)3ULL));
                                    if (!t192) {
                                        goto gm_lb50;
                                    }
                                    uint8_t t193 = gm_l2;
                                    if (t193) {
                                        gm_l10 = ((uint8_t)1);
                                    } else {
                                        uint64_t t194 = gm_l4;
                                        void * t195 = gm_l0;
                                        uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)t195) + 72));
                                        uint8_t t197 = ((t194 == t196));
                                        gm_l10 = t197;
                                    }
                                    uint8_t t198 = gm_l10;
                                    if (t198) {
                                        gm_l9 = ((uint8_t)1);
                                    } else {
                                        void * t199 = gm_l0;
                                        void * t200 = GM_LD(void *, (((uint8_t *)t199) + 8));
                                        uint64_t t201 = GM_LD(uint64_t, ((((uint8_t *)t199) + 8) + 8));
                                        uint64_t t202 = gm_l4;
                                        uint64_t x205 = t202;
                                        uint64_t r203 = (uint64_t)(x205 - ((uint64_t)1ULL)); bool o204 = r203 > x205;
                                        if (o204) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 600, 64);
                                        uint64_t t206 = r203;
                                        if ((uintptr_t)t206 >= (uintptr_t)(t201)) gm_trap_index((uintptr_t)t206, t201, gm_srcp33bek143l58, 600, 57);
                                        gm_t9qkh0rsooc8d t207;
                                        GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)59ULL));
                                        gm_t3fcbuehh3bs2 t208 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t200) + (uintptr_t)t206 * 48));
                                        uint8_t t209 = GM_LD(uint8_t, (((uint8_t *)&t208) + 0));
                                        uint8_t t210 = (uint8_t)(t209 == ((uint8_t)8ULL));
                                        if (t210) {
                                            gm_t9qkh0rsooc8d t211 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t208) + 8));
                                            t210 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t211), ((uint8_t *)&t207));
                                        }
                                        uint8_t t212 = (uint8_t)(!t210);
                                        gm_t3fcbuehh3bs2 t213;
                                        GM_ST(uint8_t, (uint8_t *)&t213 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t213 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t213 + 4, 0);
                                        GM_ST(uint8_t, (uint8_t *)&t213 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t213 + 10, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t213 + 12, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t213 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t213 + 24, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t213 + 0), ((uint8_t)8ULL));
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t213 + 8), t207);
                                        gm_l9 = t212;
                                    }
                                    uint8_t t214 = gm_l9;
                                    gm_l2 = t214;
                                    goto gm_lb33;
                                }
gm_lb50:;
                                {
                                    goto gm_lb33;
                                }
gm_lb51:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 595, 9);
                            }
gm_lb33:;
                        }
                        {
                            void * t215 = gm_l0;
                            void * t216 = GM_LD(void *, (((uint8_t *)t215) + 8));
                            uint64_t t217 = GM_LD(uint64_t, ((((uint8_t *)t215) + 8) + 8));
                            uint64_t t218 = gm_l4;
                            if ((uintptr_t)t218 >= (uintptr_t)(t217)) gm_trap_index((uintptr_t)t218, t217, gm_srcp33bek143l58, 603, 22);
                            {
                                {
                                    uint8_t t219 = GM_LD(uint8_t, ((((uint8_t *)t216) + (uintptr_t)t218 * 48) + 0));
                                    uint8_t t220 = (uint8_t)(t219 == ((uint8_t)0ULL));
                                    if (!t220) {
                                        goto gm_lb53;
                                    }
                                    gm_l11 = ((uint8_t)1);
                                    goto gm_lb52;
                                }
gm_lb53:;
                                {
                                    gm_l11 = ((uint8_t)0);
                                    goto gm_lb52;
                                }
gm_lb54:;
                                gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 603, 22);
                            }
gm_lb52:;
                            uint8_t t221 = gm_l11;
                            gm_l3 = t221;
                            uint64_t t222 = gm_l4;
                            uint64_t r223; bool o224 = __builtin_add_overflow(t222, ((uint64_t)1ULL), &r223);
                            if (o224) gm_trap("integer overflow in `+`", gm_srcp33bek143l58, 604, 9);
                            uint64_t t225 = r223;
                            gm_l4 = t225;
                        }
                    }
gm_lb3:;
                }
            }
        }
gm_lb1:;
    }
    {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_plain_names_j487325(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_plain_names_j487325 F;
    void * gm_l0; /* pat */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t08olq97rscn3 gm_l6; /* id */
    GM_STACK_CHECK(&F, 342u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l7;
    uint8_t gm_l8;
    {
        {
            void * t16 = gm_l0;
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)9ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((((uint8_t *)t16) + 8) + 8));
            gm_l1 = t19;
            {
                gm_trqfvmjtt4sij t20;
                gm_f_list_mho6jfm((void *)&t20, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t20;
            }
            gm_b16_8 t21 = gm_l1;
            gm_l3 = t21;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t22 = gm_l4;
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t24 = (t22 < t23);
                    if (!t24) {
                        goto gm_lb3;
                    }
                    {
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t27 = gm_l4;
                        {
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)t25) + (uintptr_t)t27 * 120), 120);
                                {
                                    {
                                        uint8_t t28 = (uint8_t)((((uint8_t *)&F.l5))[32] != 0);
                                        if (t28) {
                                            goto gm_lb9;
                                        }
                                        gm_l8 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l8 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 558, 12);
                                }
gm_lb8:;
                                uint8_t t29 = gm_l8;
                                if (t29) {
                                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                    goto gm_fdone;
                                }
                                {
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((((uint8_t *)&F.l5) + 40) + 8) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
                                        if (!t31) {
                                            goto gm_lb12;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l6), (((((uint8_t *)&F.l5) + 40) + 8) + 8), 32);
                                        }
                                        {
                                            void * t32 = (void *)((uint8_t *)&F.l2);
                                            gm_b0_1 t33 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t32, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l6)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t34 = GM_LD(uint8_t, (((((uint8_t *)&F.l5) + 40) + 8) + 0));
                                        uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                                        if (!t35) {
                                            goto gm_lb13;
                                        }
                                        void * t36 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t37;
                                        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sfdbfrv46lihd));
                                        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
                                        gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l5) + 40) + 48));
                                        gm_t08olq97rscn3 t39;
                                        GM_ST(uint32_t, (uint8_t *)&t39 + 28, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t37);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t39 + 16), t38);
                                        gm_b0_1 t40 = gm_f_push_s5rtia7((void *)NULL, cx, NULL, t36, &t39);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    {
                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 559, 9);
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 557, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t41 = gm_l4;
                    uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t42;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t43);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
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
inline __attribute__((aligned(4))) void gm_f_plain_names_j487325_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_plain_names_j487325 F;
    void * gm_l0; /* pat */
    gm_b16_8 gm_l1; /* args */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_t08olq97rscn3 gm_l6; /* id */
    GM_STACK_CHECK(&F, 342u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l7;
    uint8_t gm_l8;
    {
        {
            void * t16 = gm_l0;
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)9ULL));
            if (!t18) {
                goto gm_lb2;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((((uint8_t *)t16) + 8) + 8));
            gm_l1 = t19;
            {
                gm_trqfvmjtt4sij t20;
                gm_f_list_mho6jfm_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t20;
            }
            gm_b16_8 t21 = gm_l1;
            gm_l3 = t21;
            gm_l4 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t22 = gm_l4;
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint8_t t24 = (t22 < t23);
                    if (!t24) {
                        goto gm_lb3;
                    }
                    {
                        void * t25 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t27 = gm_l4;
                        {
                            {
                                memmove(((uint8_t *)&F.l5), (((uint8_t *)t25) + (uintptr_t)t27 * 120), 120);
                                {
                                    {
                                        uint8_t t28 = (uint8_t)((((uint8_t *)&F.l5))[32] != 0);
                                        if (t28) {
                                            goto gm_lb9;
                                        }
                                        gm_l8 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        gm_l8 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 558, 12);
                                }
gm_lb8:;
                                uint8_t t29 = gm_l8;
                                if (t29) {
                                    memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                    goto gm_fdone;
                                }
                                {
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((((uint8_t *)&F.l5) + 40) + 8) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)1ULL));
                                        if (!t31) {
                                            goto gm_lb12;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l6), (((((uint8_t *)&F.l5) + 40) + 8) + 8), 32);
                                        }
                                        {
                                            void * t32 = (void *)((uint8_t *)&F.l2);
                                            gm_b0_1 t33 = gm_f_push_s5rtia7_sso7d0d((void *)NULL, cx, NULL, t32, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l6)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb11;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t34 = GM_LD(uint8_t, (((((uint8_t *)&F.l5) + 40) + 8) + 0));
                                        uint8_t t35 = (uint8_t)(t34 == ((uint8_t)0ULL));
                                        if (!t35) {
                                            goto gm_lb13;
                                        }
                                        void * t36 = (void *)((uint8_t *)&F.l2);
                                        gm_b16_8 t37;
                                        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sfdbfrv46lihd));
                                        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
                                        gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)&F.l5) + 40) + 48));
                                        gm_t08olq97rscn3 t39;
                                        GM_ST(uint32_t, (uint8_t *)&t39 + 28, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t39 + 0), t37);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t39 + 16), t38);
                                        gm_b0_1 t40 = gm_f_push_s5rtia7_sso7d0d((void *)NULL, cx, NULL, t36, &t39);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb11;
                                    }
gm_lb13:;
                                    {
                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                        goto gm_fdone;
                                    }
gm_lb14:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 559, 9);
                                }
gm_lb11:;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 557, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t41 = gm_l4;
                    uint64_t t42 = (uint64_t)((uint64_t)t41 + (uint64_t)((uint64_t)1ULL));
                    gm_l4 = t42;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t43);
                ((uint8_t *)&gm_l7)[16] = 1;
            }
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_reject_assign_after_cond_utj4j69(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_reject_assign_after_cond_utj4j69 F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    uint8_t gm_l2; /* named */
    GM_STACK_CHECK(&F, 475u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l4;
    void * t5 = gm_l0;
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)22ULL));
    uint8_t t7 = gm_f_at_54906rm(t5, t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        gm_t9qkh0rsooc8d t9;
        ((uint8_t *)&t9)[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&t9 + 1), GM_ZERO(gm_b0_1));
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    gm_tl874t2atnlh3 t11 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t10));
    gm_l1 = t11;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 72));
    uint64_t x19 = t16;
    uint64_t r17 = (uint64_t)(x19 - ((uint64_t)1ULL)); bool o18 = r17 > x19;
    if (o18) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 189, 21);
    uint64_t t20 = r17;
    if ((uintptr_t)t20 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t20, t14, gm_srcp33bek143l58, 189, 14);
    {
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)t20 * 48) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 189, 14);
    }
gm_lb1:;
    {
        gm_tl874t2atnlh3 t23 = gm_l1;
        uint8_t t24 = gm_l2;
        if (t24) {
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sg0v3k1drvvpq));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(47));
            gm_l4 = t25;
        } else {
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(0));
            gm_l4 = t26;
        }
        gm_b16_8 t27 = gm_l4;
        gm_tnpifv20irnph t28;
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
        gm_b16_8 t29 = gm_f_format_qt96oof((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
        gm_t4gut2c9fj1kt t31;
        gm_f_error_s6hn871((void *)&t31, (void *)NULL, cx, NULL, t23, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t31;
    }
    void * t32 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s2fp7iapio2lo));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(10));
    gm_tl874t2atnlh3 t34 = gm_l1;
    gm_b16_8 t35;
    GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sgpdmvc9s0d2p));
    GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(2));
    gm_b0_1 t36 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t32, t33, t34, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t37 = gm_l0;
        gm_b0_1 t38 = gm_f_fail_diag_u0q4kp3((void *)NULL, cx, NULL, t37, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t39;
    ((uint8_t *)&t39)[0] = 1;
    GM_ST(gm_b0_1, ((uint8_t *)&t39 + 1), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_reject_assign_after_cond_utj4j69_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_reject_assign_after_cond_utj4j69 F;
    void * gm_l0; /* p */
    gm_tl874t2atnlh3 gm_l1; /* at */
    uint8_t gm_l2; /* named */
    GM_STACK_CHECK(&F, 475u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l4;
    void * t5 = gm_l0;
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)22ULL));
    uint8_t t7 = gm_f_at_54906rm(t5, t6);
    uint8_t t8 = (uint8_t)!t7;
    if (t8) {
        gm_t9qkh0rsooc8d t9;
        ((uint8_t *)&t9)[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&t9 + 1), GM_ZERO(gm_b0_1));
        F.ret = t9;
        goto gm_fret;
    }
    void * t10 = gm_l0;
    gm_tl874t2atnlh3 t11 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_bm4ll8d(t10));
    gm_l1 = t11;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
    uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
    void * t15 = gm_l0;
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 72));
    uint64_t x19 = t16;
    uint64_t r17 = (uint64_t)(x19 - ((uint64_t)1ULL)); bool o18 = r17 > x19;
    if (o18) gm_trap("integer overflow in `-`", gm_srcp33bek143l58, 189, 21);
    uint64_t t20 = r17;
    if ((uintptr_t)t20 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t20, t14, gm_srcp33bek143l58, 189, 14);
    {
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)t20 * 48) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)0ULL));
            if (!t22) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 189, 14);
    }
gm_lb1:;
    {
        gm_tl874t2atnlh3 t23 = gm_l1;
        uint8_t t24 = gm_l2;
        if (t24) {
            gm_b16_8 t25;
            GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sg0v3k1drvvpq));
            GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(47));
            gm_l4 = t25;
        } else {
            gm_b16_8 t26;
            GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(0));
            gm_l4 = t26;
        }
        gm_b16_8 t27 = gm_l4;
        gm_tnpifv20irnph t28;
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t27);
        gm_b16_8 t29 = gm_f_format_qt96oof_sso7d0d((void *)NULL, cx, NULL, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&t29));
        gm_t4gut2c9fj1kt t31;
        gm_f_error_s6hn871_sso7d0d((void *)&t31, (void *)NULL, cx, NULL, t23, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t31;
    }
    void * t32 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t33;
    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s2fp7iapio2lo));
    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(10));
    gm_tl874t2atnlh3 t34 = gm_l1;
    gm_b16_8 t35;
    GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sgpdmvc9s0d2p));
    GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(2));
    gm_b0_1 t36 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t32, t33, t34, t35);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t37 = gm_l0;
        gm_b0_1 t38 = gm_f_fail_diag_u0q4kp3_sso7d0d((void *)NULL, cx, NULL, t37, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_t9qkh0rsooc8d t39;
    ((uint8_t *)&t39)[0] = 1;
    GM_ST(gm_b0_1, ((uint8_t *)&t39 + 1), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_block_like_8e0988t(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_block_like_8e0988t F;
    void * gm_l0; /* p */
    gm_t9qkh0rsooc8d gm_l1; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 376u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    gm_t3fcbuehh3bs2 gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    void * t7 = gm_l0;
    gm_f_kind_k239kpg((void *)&gm_l3, t7);
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)2ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t10 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l3) + 8));
            gm_l1 = t10;
            gm_t9qkh0rsooc8d t11 = gm_l1;
            void * t12 = gm_l0;
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)t12) + 176));
            uint8_t t14 = 0;
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t13) + 8)); i++) if (gm_eq2ceic3f8rp(((uint8_t *)GM_LD(void *, ((uint8_t *)&t13))) + i * 1, ((uint8_t *)&t11))) { t14 = 1; break; }
            uint8_t t15 = (uint8_t)(!t14);
            if (t15) {
                gm_t9qkh0rsooc8d t16 = gm_l1;
                gm_t9qkh0rsooc8d t17;
                GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)13ULL));
                gm_t9qkh0rsooc8d t18;
                GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)17ULL));
                gm_t9qkh0rsooc8d t19;
                GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)30ULL));
                gm_t9qkh0rsooc8d t20;
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t21;
                GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)31ULL));
                gm_t9qkh0rsooc8d t22;
                GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)29ULL));
                gm_t9rbkbpjtolar t23;
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 0), t17);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 1), t18);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 2), t19);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 3), t20);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 4), t21);
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t23 + 5), t22);
                uint8_t t24 = 0;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 0, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 1, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 2, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 3, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 4, ((uint8_t *)&t16))) t24 = 1;
                if (gm_eq2ceic3f8rp(((uint8_t *)&t23) + 5, ((uint8_t *)&t16))) t24 = 1;
                uint8_t t25 = (uint8_t)(t24);
                if (t25) {
                    gm_l5 = ((uint8_t)1);
                } else {
                    gm_t9qkh0rsooc8d t26 = gm_l1;
                    gm_t9qkh0rsooc8d t27;
                    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)4ULL));
                    gm_t9qkh0rsooc8d t28;
                    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)8ULL));
                    gm_t0am46iohlpol t29;
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 0), t27);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t29 + 1), t28);
                    uint8_t t30 = 0;
                    if (gm_eq2ceic3f8rp(((uint8_t *)&t29) + 0, ((uint8_t *)&t26))) t30 = 1;
                    if (gm_eq2ceic3f8rp(((uint8_t *)&t29) + 1, ((uint8_t *)&t26))) t30 = 1;
                    uint8_t t31 = (uint8_t)(t30);
                    if (t31) {
                        void * t32 = gm_l0;
                        gm_t9qkh0rsooc8d t33;
                        GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)66ULL));
                        uint8_t t34 = gm_f_nth_is_3fgqmcb(t32, ((uint64_t)1ULL), t33);
                        gm_l6 = t34;
                    } else {
                        gm_l6 = ((uint8_t)0);
                    }
                    uint8_t t35 = gm_l6;
                    gm_l5 = t35;
                }
                uint8_t t36 = gm_l5;
                gm_l4 = t36;
            } else {
                gm_l4 = ((uint8_t)0);
            }
            uint8_t t37 = gm_l4;
            gm_l2 = t37;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)8ULL));
            if (!t39) {
                goto gm_lb3;
            }
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)&gm_l3) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)66ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)0ULL));
            if (!t43) {
                goto gm_lb4;
            }
            void * t44 = gm_l0;
            gm_t9qkh0rsooc8d t45;
            GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)56ULL));
            uint8_t t46 = gm_f_nth_is_3fgqmcb(t44, ((uint64_t)1ULL), t45);
            if (t46) {
                void * t47 = gm_l0;
                gm_t3fcbuehh3bs2 t48;
                gm_f_nth_c0r2nvs((void *)&t48, t47, ((uint64_t)2ULL));
                gm_t9qkh0rsooc8d t49;
                GM_ST(uint8_t, ((uint8_t *)&t49 + 0), ((uint8_t)12ULL));
                gm_t9qkh0rsooc8d t50;
                GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)30ULL));
                gm_t9qkh0rsooc8d t51;
                GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)31ULL));
                gm_t3fcbuehh3bs2 t52;
                GM_ST(uint8_t, (uint8_t *)&t52 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t52 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t52 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t52 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t52 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t52 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t52 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t52 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t52 + 8), t49);
                gm_t3fcbuehh3bs2 t53;
                GM_ST(uint8_t, (uint8_t *)&t53 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t53 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t53 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t53 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t53 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t53 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t53 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t53 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t53 + 8), t50);
                gm_t3fcbuehh3bs2 t54;
                GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
                GM_ST(uint8_t, (uint8_t *)&t54 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t54 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t54 + 12, 0);
                GM_ST(uint64_t, (uint8_t *)&t54 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t54 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)2ULL));
                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t54 + 8), t51);
                gm_t41cj6gvba3r8 t55;
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 0), t52);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 32), t53);
                GM_ST(gm_t3fcbuehh3bs2, ((uint8_t *)&t55 + 64), t54);
                uint8_t t56 = 0;
                if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 0, ((uint8_t *)&t48))) t56 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 32, ((uint8_t *)&t48))) t56 = 1;
                if (gm_eqt7ftn1841u(((uint8_t *)&t55) + 64, ((uint8_t *)&t48))) t56 = 1;
                uint8_t t57 = (uint8_t)(t56);
                gm_l7 = t57;
            } else {
                gm_l7 = ((uint8_t)0);
            }
            uint8_t t58 = gm_l7;
            gm_l2 = t58;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcp33bek143l58, 301, 54);
    }
gm_lb1:;
    uint8_t t59 = gm_l2;
    F.ret = t59;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_stmt_expr_vt80l79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_stmt_expr_vt80l79 F;
    void * gm_l0; /* p */
    void * gm_l2; /* e */
    GM_STACK_CHECK(&F, 388u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)a1) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = GM_LD(void *, ((((uint8_t *)a1) + 8) + 8));
            gm_l2 = t8;
            void * t9 = gm_l2;
            memmove(gm_out, ((uint8_t *)t9), 96);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)a1) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)8ULL));
            if (!t11) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)a1) + 8) + 8), 40);
            }
            {
                void * t12 = gm_l0;
                gm_t79rbdv4rafe5 t13 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l3));
                gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
                gm_tgred596vnmpr t15;
                GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 56, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 64, 0);
                GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)43ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t15 + 8), t13);
                gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t12, &t15, GM_CONV(gm_cseahvg8v7p0vs, t14));
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_ir0h3tc((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t18 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t17, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t19 = gm_l0;
        void * t20 = gm_l0;
        uint32_t t21 = gm_f_next_id_a7upaf4(t20);
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t23 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
        gm_t79rbdv4rafe5 t24;
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 8), t22);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t24 + 24), t23);
        gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
        gm_tgred596vnmpr t26;
        GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t26 + 8), t24);
        gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t19, &t26, GM_CONV(gm_cseahvg8v7p0vs, t25));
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
inline __attribute__((aligned(4))) void gm_f_stmt_expr_vt80l79_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_stmt_expr_vt80l79 F;
    void * gm_l0; /* p */
    void * gm_l2; /* e */
    GM_STACK_CHECK(&F, 388u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)a1) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)2ULL));
            if (!t7) {
                goto gm_lb2;
            }
            void * t8 = GM_LD(void *, ((((uint8_t *)a1) + 8) + 8));
            gm_l2 = t8;
            void * t9 = gm_l2;
            memmove(gm_out, ((uint8_t *)t9), 96);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)a1) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)8ULL));
            if (!t11) {
                goto gm_lb4;
            }
            {
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)a1) + 8) + 8), 40);
            }
            {
                void * t12 = gm_l0;
                gm_t79rbdv4rafe5 t13 = GM_LD(gm_t79rbdv4rafe5, ((uint8_t *)&F.l3));
                gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
                gm_tgred596vnmpr t15;
                GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 48, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 56, 0);
                GM_ST(uint64_t, (uint8_t *)&t15 + 64, 0);
                GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)43ULL));
                GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t15 + 8), t13);
                gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t12, &t15, GM_CONV(gm_cseahvg8v7p0vs, t14));
                goto gm_fdone;
            }
        }
gm_lb4:;
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t16;
        gm_f_list_ir0h3tc_sso7d0d((void *)&t16, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t16;
    }
    {
        void * t17 = (void *)((uint8_t *)&F.l4);
        gm_b0_1 t18 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t17, &(*(gm_t3u9fpb8pe342 *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t19 = gm_l0;
        void * t20 = gm_l0;
        uint32_t t21 = gm_f_next_id_a7upaf4(t20);
        gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        gm_tl874t2atnlh3 t23 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
        gm_t79rbdv4rafe5 t24;
        GM_ST(uint32_t, (uint8_t *)&t24 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t24 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t24 + 0), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t24 + 8), t22);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t24 + 24), t23);
        gm_tl874t2atnlh3 t25 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 128));
        gm_tgred596vnmpr t26;
        GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t26 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t26 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t26 + 8), t24);
        gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t19, &t26, GM_CONV(gm_cseahvg8v7p0vs, t25));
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
inline __attribute__((aligned(4))) void gm_f_wrap_prefix_1ubklhi(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_wrap_prefix_1ubklhi F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* prefix */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 649u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        memmove(gm_out, ((uint8_t *)a2), 96);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_ir0h3tc((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t4;
    }
    void * t5 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_b0_1 t8 = gm_f_extend_nkql463((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t9 = (void *)((uint8_t *)&F.l3);
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_next_id_a7upaf4(t10);
        void * t12 = gm_f_box_j4urmed((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 80));
        gm_tafvjh6cpln4f t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t14 + 8), t12);
        gm_t3u9fpb8pe342 t15;
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t11);
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t15 + 8), t14);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t15 + 128), t13);
        gm_b0_1 t16 = gm_f_push_d6c76ud((void *)NULL, cx, NULL, t9, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)t17));
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t20, gm_srcp33bek143l58, 699, 44);
    uint32_t t21 = GM_LD(uint32_t, (((((uint8_t *)t19) + (uintptr_t)((uint64_t)0ULL) * 144) + 128) + 4));
    uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)a2) + 80) + 8));
    gm_tl874t2atnlh3 t23;
    GM_ST(uint32_t, ((uint8_t *)&t23 + 0), t18);
    GM_ST(uint32_t, ((uint8_t *)&t23 + 4), t21);
    GM_ST(uint32_t, ((uint8_t *)&t23 + 8), t22);
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l0;
        uint32_t t26 = gm_f_next_id_a7upaf4(t25);
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t28 = gm_l4;
        gm_t79rbdv4rafe5 t29;
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t29 + 0), t26);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 8), t27);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t29 + 24), t28);
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tgred596vnmpr t31;
        GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t31 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t31 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t31 + 8), t29);
        gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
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
inline __attribute__((aligned(4))) void gm_f_wrap_prefix_1ubklhi_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_wrap_prefix_1ubklhi F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* prefix */
    gm_tl874t2atnlh3 gm_l4; /* whole */
    GM_STACK_CHECK(&F, 649u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        memmove(gm_out, ((uint8_t *)a2), 96);
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_ir0h3tc_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t4;
    }
    void * t5 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t6 = gm_l1;
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    gm_b0_1 t8 = gm_f_extend_nkql463_sso7d0d((void *)NULL, cx, NULL, t5, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t9 = (void *)((uint8_t *)&F.l3);
        void * t10 = gm_l0;
        uint32_t t11 = gm_f_next_id_a7upaf4(t10);
        void * t12 = gm_f_box_j4urmed_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)a2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 80));
        gm_tafvjh6cpln4f t14;
        memset(&t14, 0, sizeof t14);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 0), ((uint8_t)2ULL));
        GM_ST(void *, ((uint8_t *)&t14 + 8), t12);
        gm_t3u9fpb8pe342 t15;
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 140, 0);
        GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t11);
        GM_ST(gm_tafvjh6cpln4f, ((uint8_t *)&t15 + 8), t14);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t15 + 128), t13);
        gm_b0_1 t16 = gm_f_push_d6c76ud_sso7d0d((void *)NULL, cx, NULL, t9, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    uint32_t t18 = GM_LD(uint32_t, ((uint8_t *)t17));
    void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t20, gm_srcp33bek143l58, 699, 44);
    uint32_t t21 = GM_LD(uint32_t, (((((uint8_t *)t19) + (uintptr_t)((uint64_t)0ULL) * 144) + 128) + 4));
    uint32_t t22 = GM_LD(uint32_t, ((((uint8_t *)a2) + 80) + 8));
    gm_tl874t2atnlh3 t23;
    GM_ST(uint32_t, ((uint8_t *)&t23 + 0), t18);
    GM_ST(uint32_t, ((uint8_t *)&t23 + 4), t21);
    GM_ST(uint32_t, ((uint8_t *)&t23 + 8), t22);
    gm_l4 = t23;
    {
        void * t24 = gm_l0;
        void * t25 = gm_l0;
        uint32_t t26 = gm_f_next_id_a7upaf4(t25);
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_tl874t2atnlh3 t28 = gm_l4;
        gm_t79rbdv4rafe5 t29;
        GM_ST(uint32_t, (uint8_t *)&t29 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t29 + 36, 0);
        GM_ST(uint32_t, ((uint8_t *)&t29 + 0), t26);
        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 8), t27);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t29 + 24), t28);
        gm_tl874t2atnlh3 t30 = gm_l4;
        gm_tgred596vnmpr t31;
        GM_ST(uint8_t, (uint8_t *)&t31 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t31 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t31 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 56, 0);
        GM_ST(uint64_t, (uint8_t *)&t31 + 64, 0);
        GM_ST(uint8_t, ((uint8_t *)&t31 + 0), ((uint8_t)43ULL));
        GM_ST(gm_t79rbdv4rafe5, ((uint8_t *)&t31 + 8), t29);
        gm_f_mk_expr_53qj7nd((void *)&(*(gm_t5si4verbkncp *)gm_out), t24, &t31, GM_CONV(gm_cseahvg8v7p0vs, t30));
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
