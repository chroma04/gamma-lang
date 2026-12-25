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
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_10_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; uint32_t f2; uint8_t pe[4]; } gm_t1opl54lmn5nv;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint8_t f2; uint8_t pe[3]; } gm_tilqfqdpj446h;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_t9805qtonbsag f0; void * f1; } gm_t12ib7gg43lh0;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t1opl54lmn5nv) == 24 && _Alignof(gm_t1opl54lmn5nv) == 8 && offsetof(gm_t1opl54lmn5nv, f0) == 0 && offsetof(gm_t1opl54lmn5nv, f1) == 8 && offsetof(gm_t1opl54lmn5nv, f2) == 16, "layout of `OpenBlock`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; } gm_t5hdnnftkup6m;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t p2[4]; gm_b16_8 f2; } gm_temv198mna2jp;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint64_t f2; } gm_tftksr4op114e;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; } gm_thervm8j23qet;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; } gm_thognv9odov03;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; } gm_tif3elqk01bdl;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tilqfqdpj446h) == 12 && _Alignof(gm_tilqfqdpj446h) == 4 && offsetof(gm_tilqfqdpj446h, f0) == 0 && offsetof(gm_tilqfqdpj446h, f1) == 4 && offsetof(gm_tilqfqdpj446h, f2) == 8, "layout of `(dst: u32, f: u32, second: bool)`");
typedef struct { gm_b16_8 f0; gm_tf5srh4mp4b3i f1; } gm_tj64ui6kruni6;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_t1opl54lmn5nv f0; uint8_t f1; uint8_t pe[7]; } gm_tmjaknujsf0ds;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tmqm4tk26rmca;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint8_t pe[4]; } gm_tommf4j9upomc;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; gm_t9805qtonbsag f3; } gm_tp4rm55bg84ue;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_trt0mvq732stt;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_t9805qtonbsag f4; } gm_tso83rjb3trih;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
typedef struct { gm_t9805qtonbsag f0; uint8_t f1; uint8_t pe[3]; } gm_tve56d3t8b8jf;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t12ib7gg43lh0) == 16 && _Alignof(gm_t12ib7gg43lh0) == 8 && offsetof(gm_t12ib7gg43lh0, f0) == 0 && offsetof(gm_t12ib7gg43lh0, f1) == 8, "layout of `(dst: ?u32, expr: ^Expr)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
typedef struct { gm_tso83rjb3trih f0; uint8_t f1; uint8_t pe[7]; } gm_t3sgnjno5kla9;
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t5hdnnftkup6m) == 24 && _Alignof(gm_t5hdnnftkup6m) == 8 && offsetof(gm_t5hdnnftkup6m, f0) == 0 && offsetof(gm_t5hdnnftkup6m, f1) == 16 && offsetof(gm_t5hdnnftkup6m, f2) == 20, "layout of `(string, u32, u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_b16_8 v1; } f1; } gm_t5o0tpv5jka2l;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_thognv9odov03 v0; gm_tiilmfd16v3fc v1; } f1; } gm_tbf8u1b86cgmi;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; } gm_td7pkamr64l0c;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
_Static_assert(sizeof(gm_temv198mna2jp) == 40 && _Alignof(gm_temv198mna2jp) == 8 && offsetof(gm_temv198mna2jp, f0) == 0 && offsetof(gm_temv198mna2jp, f1) == 16 && offsetof(gm_temv198mna2jp, f2) == 24, "layout of `(string, u32, string)`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tftksr4op114e) == 40 && _Alignof(gm_tftksr4op114e) == 8 && offsetof(gm_tftksr4op114e, f0) == 0 && offsetof(gm_tftksr4op114e, f1) == 16 && offsetof(gm_tftksr4op114e, f2) == 32, "layout of `(string, string, usize)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thervm8j23qet) == 24 && _Alignof(gm_thervm8j23qet) == 8 && offsetof(gm_thervm8j23qet, f0) == 0 && offsetof(gm_thervm8j23qet, f1) == 8, "layout of `(is_err: bool, body: []Inst)`");
_Static_assert(sizeof(gm_thognv9odov03) == 40 && _Alignof(gm_thognv9odov03) == 8 && offsetof(gm_thognv9odov03, f0) == 0 && offsetof(gm_thognv9odov03, f1) == 8 && offsetof(gm_thognv9odov03, f2) == 24, "layout of `ForeignFn`");
_Static_assert(sizeof(gm_tif3elqk01bdl) == 96 && _Alignof(gm_tif3elqk01bdl) == 8 && offsetof(gm_tif3elqk01bdl, f0) == 0 && offsetof(gm_tif3elqk01bdl, f1) == 16 && offsetof(gm_tif3elqk01bdl, f2) == 32 && offsetof(gm_tif3elqk01bdl, f3) == 48 && offsetof(gm_tif3elqk01bdl, f4) == 64 && offsetof(gm_tif3elqk01bdl, f5) == 80, "layout of `(string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tj64ui6kruni6) == 32 && _Alignof(gm_tj64ui6kruni6) == 8 && offsetof(gm_tj64ui6kruni6, f0) == 0 && offsetof(gm_tj64ui6kruni6, f1) == 16, "layout of `(string, ?usize)`");
typedef struct { gm_b16_8 f0; gm_tftksr4op114e f1; } gm_tkhqs8s0ejlb0;
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmjaknujsf0ds) == 32 && _Alignof(gm_tmjaknujsf0ds) == 8 && offsetof(gm_tmjaknujsf0ds, f0) == 0 && offsetof(gm_tmjaknujsf0ds, f1) == 24, "layout of `?OpenBlock`");
_Static_assert(sizeof(gm_tmqm4tk26rmca) == 40 && _Alignof(gm_tmqm4tk26rmca) == 8 && offsetof(gm_tmqm4tk26rmca, f0) == 0 && offsetof(gm_tmqm4tk26rmca, f1) == 8 && offsetof(gm_tmqm4tk26rmca, f2) == 24, "layout of `Defer`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tommf4j9upomc) == 24 && _Alignof(gm_tommf4j9upomc) == 8 && offsetof(gm_tommf4j9upomc, f0) == 0 && offsetof(gm_tommf4j9upomc, f1) == 16, "layout of `(string, u32)`");
_Static_assert(sizeof(gm_tp4rm55bg84ue) == 20 && _Alignof(gm_tp4rm55bg84ue) == 4 && offsetof(gm_tp4rm55bg84ue, f0) == 0 && offsetof(gm_tp4rm55bg84ue, f1) == 4 && offsetof(gm_tp4rm55bg84ue, f2) == 8 && offsetof(gm_tp4rm55bg84ue, f3) == 12, "layout of `LoopLabels`");
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; } f1; } gm_tqgtd5gtgj65s;
typedef struct { gm_t9805qtonbsag f0; gm_t15hmfia7l7vj f1; uint8_t p2[4]; gm_b16_8 f2; } gm_tqkqc96a8t66p;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_trt0mvq732stt) == 32 && _Alignof(gm_trt0mvq732stt) == 8 && offsetof(gm_trt0mvq732stt, f0) == 0 && offsetof(gm_trt0mvq732stt, f1) == 8 && offsetof(gm_trt0mvq732stt, f2) == 24, "layout of `(dst: u32, bytes: string, c: bool)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tso83rjb3trih) == 64 && _Alignof(gm_tso83rjb3trih) == 8 && offsetof(gm_tso83rjb3trih, f0) == 0 && offsetof(gm_tso83rjb3trih, f1) == 8 && offsetof(gm_tso83rjb3trih, f2) == 24 && offsetof(gm_tso83rjb3trih, f3) == 40 && offsetof(gm_tso83rjb3trih, f4) == 56, "layout of `Installing`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_tve56d3t8b8jf) == 12 && _Alignof(gm_tve56d3t8b8jf) == 4 && offsetof(gm_tve56d3t8b8jf, f0) == 0 && offsetof(gm_tve56d3t8b8jf, f1) == 8, "layout of `?SingleHandler`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; uint64_t f2; gm_b16_8 f3; } gm_tvj2d4ir9qdbr;
typedef struct { uint32_t f0; gm_ts6oqppjh0ba3 f1; uint8_t p2[10]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_t1ctgp8j1v2as;
typedef struct { gm_t7b7esi3n9r90 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_t1s3s9ds8udn4;
_Static_assert(sizeof(gm_t3sgnjno5kla9) == 72 && _Alignof(gm_t3sgnjno5kla9) == 8 && offsetof(gm_t3sgnjno5kla9, f0) == 0 && offsetof(gm_t3sgnjno5kla9, f1) == 64, "layout of `?Installing`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint32_t f0; gm_tmn7n0n9raou5 f1; uint8_t p2[4]; gm_t7b7esi3n9r90 f2; } gm_t5hdm76ui2uro;
_Static_assert(sizeof(gm_t5o0tpv5jka2l) == 40 && _Alignof(gm_t5o0tpv5jka2l) == 8 && offsetof(gm_t5o0tpv5jka2l, f0) == 0 && offsetof(gm_t5o0tpv5jka2l, f1) == 8, "layout of `Unsup!string`");
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t p3[12]; gm_t7b7esi3n9r90 f3; } gm_t8rrrcunvsibs;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tbf8u1b86cgmi) == 48 && _Alignof(gm_tbf8u1b86cgmi) == 8 && offsetof(gm_tbf8u1b86cgmi, f0) == 0 && offsetof(gm_tbf8u1b86cgmi, f1) == 8, "layout of `ScopeKind`");
typedef struct { uint32_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; } gm_tbto4k5jg9fve;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; uint32_t f2; uint8_t pe[12]; } gm_tcpisgbff1dqv;
_Static_assert(sizeof(gm_td7pkamr64l0c) == 80 && _Alignof(gm_td7pkamr64l0c) == 8 && offsetof(gm_td7pkamr64l0c, f0) == 0 && offsetof(gm_td7pkamr64l0c, f1) == 40, "layout of `ScopeState`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint8_t pe[8]; } gm_tejc6vv5sqno9;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tvj2d4ir9qdbr v0; gm_tkhqs8s0ejlb0 v1; } f1; } gm_tf0a9ejd8oemj;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; uint8_t f4; uint8_t p5[7]; uint64_t f5; } gm_tgroihbjsmdvm;
_Static_assert(sizeof(gm_tkhqs8s0ejlb0) == 56 && _Alignof(gm_tkhqs8s0ejlb0) == 8 && offsetof(gm_tkhqs8s0ejlb0, f0) == 0 && offsetof(gm_tkhqs8s0ejlb0, f1) == 16, "layout of `(ptr: string, key: ViewKey)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
typedef struct { gm_tbf8u1b86cgmi f0; uint32_t f1; uint8_t p2[4]; gm_trqfvmjtt4sij f2; uint64_t f3; void * f4; void * f5; } gm_tnvlimrgaoadd;
_Static_assert(sizeof(gm_tqgtd5gtgj65s) == 40 && _Alignof(gm_tqgtd5gtgj65s) == 8 && offsetof(gm_tqgtd5gtgj65s, f0) == 0 && offsetof(gm_tqgtd5gtgj65s, f1) == 8, "layout of `Unsup!()`");
_Static_assert(sizeof(gm_tqkqc96a8t66p) == 40 && _Alignof(gm_tqkqc96a8t66p) == 8 && offsetof(gm_tqkqc96a8t66p, f0) == 0 && offsetof(gm_tqkqc96a8t66p, f1) == 8 && offsetof(gm_tqkqc96a8t66p, f2) == 24, "layout of `(dst: ?u32, op: Builtin, args: []Value)`");
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[11]; gm_t7b7esi3n9r90 f2; gm_t7b7esi3n9r90 f3; } gm_tr6ll1dg9imrl;
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
_Static_assert(sizeof(gm_tvj2d4ir9qdbr) == 64 && _Alignof(gm_tvj2d4ir9qdbr) == 8 && offsetof(gm_tvj2d4ir9qdbr, f0) == 0 && offsetof(gm_tvj2d4ir9qdbr, f1) == 16 && offsetof(gm_tvj2d4ir9qdbr, f2) == 40 && offsetof(gm_tvj2d4ir9qdbr, f3) == 48, "layout of `(b: string, c: ?string, c_len: u64, off: string)`");
typedef struct { gm_t9805qtonbsag f0; uint8_t p1[8]; gm_tllthq21h2f0k f1; gm_b16_8 f2; } gm_t116nudii5c54;
_Static_assert(sizeof(gm_t1ctgp8j1v2as) == 112 && _Alignof(gm_t1ctgp8j1v2as) == 16 && offsetof(gm_t1ctgp8j1v2as, f0) == 0 && offsetof(gm_t1ctgp8j1v2as, f1) == 4 && offsetof(gm_t1ctgp8j1v2as, f2) == 16 && offsetof(gm_t1ctgp8j1v2as, f3) == 64, "layout of `(dst: u32, op: BinOp, a: Value, b: Value)`");
_Static_assert(sizeof(gm_t1s3s9ds8udn4) == 80 && _Alignof(gm_t1s3s9ds8udn4) == 16 && offsetof(gm_t1s3s9ds8udn4, f0) == 0 && offsetof(gm_t1s3s9ds8udn4, f1) == 48 && offsetof(gm_t1s3s9ds8udn4, f2) == 64, "layout of `(cond: Value, then: []Inst, else_: []Inst)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t3349g713hmcr;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tlg23kb3oj23s f1; uint32_t f2; uint8_t pe[4]; } gm_t4j77n1ssj077;
_Static_assert(sizeof(gm_t5hdm76ui2uro) == 64 && _Alignof(gm_t5hdm76ui2uro) == 16 && offsetof(gm_t5hdm76ui2uro, f0) == 0 && offsetof(gm_t5hdm76ui2uro, f1) == 4 && offsetof(gm_t5hdm76ui2uro, f2) == 16, "layout of `(dst: u32, kind: Coercion, v: Value)`");
typedef struct { gm_tlg23kb3oj23s f0; uint8_t p1[8]; gm_t7b7esi3n9r90 f1; } gm_t6fp3q71vjrmk;
typedef struct { gm_t7b7esi3n9r90 f0; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t6j9ipvj0d6k5;
typedef struct { gm_t7pnmbsgd9mnq f0; gm_tf8kfhcnval78 f1; } gm_t7dcjsiqi95h3;
_Static_assert(sizeof(gm_t8rrrcunvsibs) == 128 && _Alignof(gm_t8rrrcunvsibs) == 16 && offsetof(gm_t8rrrcunvsibs, f0) == 0 && offsetof(gm_t8rrrcunvsibs, f1) == 16 && offsetof(gm_t8rrrcunvsibs, f2) == 64 && offsetof(gm_t8rrrcunvsibs, f3) == 80, "layout of `(dst: u32, whole: Value, index: u32, v: Value)`");
_Static_assert(sizeof(gm_t9i04n6j2d1gi) == 64 && _Alignof(gm_t9i04n6j2d1gi) == 16 && offsetof(gm_t9i04n6j2d1gi, f0) == 0 && offsetof(gm_t9i04n6j2d1gi, f1) == 16, "layout of `Sink`");
_Static_assert(sizeof(gm_tbto4k5jg9fve) == 64 && _Alignof(gm_tbto4k5jg9fve) == 16 && offsetof(gm_tbto4k5jg9fve, f0) == 0 && offsetof(gm_tbto4k5jg9fve, f1) == 4 && offsetof(gm_tbto4k5jg9fve, f2) == 16, "layout of `(dst: u32, op: UnOp, a: Value)`");
_Static_assert(sizeof(gm_tcpisgbff1dqv) == 80 && _Alignof(gm_tcpisgbff1dqv) == 16 && offsetof(gm_tcpisgbff1dqv, f0) == 0 && offsetof(gm_tcpisgbff1dqv, f1) == 16 && offsetof(gm_tcpisgbff1dqv, f2) == 64, "layout of `(dst: u32, v: Value, index: u32)`");
typedef struct { gm_tnvlimrgaoadd f0; uint8_t f1; uint8_t pe[7]; } gm_tecves66ek1ch;
_Static_assert(sizeof(gm_tejc6vv5sqno9) == 64 && _Alignof(gm_tejc6vv5sqno9) == 16 && offsetof(gm_tejc6vv5sqno9, f0) == 0 && offsetof(gm_tejc6vv5sqno9, f1) == 48 && offsetof(gm_tejc6vv5sqno9, f2) == 52, "layout of `(cond: Value, negated: bool, label: u32)`");
_Static_assert(sizeof(gm_tf0a9ejd8oemj) == 72 && _Alignof(gm_tf0a9ejd8oemj) == 8 && offsetof(gm_tf0a9ejd8oemj, f0) == 0 && offsetof(gm_tf0a9ejd8oemj, f1) == 8, "layout of `SafePlace`");
_Static_assert(sizeof(gm_tf4lk4crue8vt) == 64 && _Alignof(gm_tf4lk4crue8vt) == 16 && offsetof(gm_tf4lk4crue8vt, f0) == 0 && offsetof(gm_tf4lk4crue8vt, f1) == 16, "layout of `(dst: u32, v: Value)`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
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
_Static_assert(sizeof(gm_tnvlimrgaoadd) == 120 && _Alignof(gm_tnvlimrgaoadd) == 8 && offsetof(gm_tnvlimrgaoadd, f0) == 0 && offsetof(gm_tnvlimrgaoadd, f1) == 48 && offsetof(gm_tnvlimrgaoadd, f2) == 56 && offsetof(gm_tnvlimrgaoadd, f3) == 96 && offsetof(gm_tnvlimrgaoadd, f4) == 104 && offsetof(gm_tnvlimrgaoadd, f5) == 112, "layout of `Scope`");
_Static_assert(sizeof(gm_tr6ll1dg9imrl) == 112 && _Alignof(gm_tr6ll1dg9imrl) == 16 && offsetof(gm_tr6ll1dg9imrl, f0) == 0 && offsetof(gm_tr6ll1dg9imrl, f1) == 4 && offsetof(gm_tr6ll1dg9imrl, f2) == 16 && offsetof(gm_tr6ll1dg9imrl, f3) == 64, "layout of `(dst: u32, negated: bool, a: Value, b: Value)`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
typedef struct { uint32_t f0; uint32_t f1; gm_b16_8 f2; uint8_t p3[8]; gm_tf8kfhcnval78 f3; gm_b16_8 f4; } gm_tvdggnhat0k99;
typedef struct { uint32_t f0; uint32_t f1; uint8_t p2[8]; gm_tf8kfhcnval78 f2; } gm_tvv8lnu6a3ppj;
_Static_assert(sizeof(gm_t116nudii5c54) == 96 && _Alignof(gm_t116nudii5c54) == 16 && offsetof(gm_t116nudii5c54, f0) == 0 && offsetof(gm_t116nudii5c54, f1) == 16 && offsetof(gm_t116nudii5c54, f2) == 80, "layout of `(dst: ?u32, callee: Callee, args: []Value)`");
_Static_assert(sizeof(gm_t3349g713hmcr) == 72 && _Alignof(gm_t3349g713hmcr) == 8 && offsetof(gm_t3349g713hmcr, f0) == 0 && offsetof(gm_t3349g713hmcr, f1) == 8 && offsetof(gm_t3349g713hmcr, f2) == 64, "layout of `(dst: u32, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t4j77n1ssj077) == 72 && _Alignof(gm_t4j77n1ssj077) == 8 && offsetof(gm_t4j77n1ssj077, f0) == 0 && offsetof(gm_t4j77n1ssj077, f1) == 8 && offsetof(gm_t4j77n1ssj077, f2) == 64, "layout of `(dst: u32, place: Place, variant: u32)`");
_Static_assert(sizeof(gm_t6fp3q71vjrmk) == 112 && _Alignof(gm_t6fp3q71vjrmk) == 16 && offsetof(gm_t6fp3q71vjrmk, f0) == 0 && offsetof(gm_t6fp3q71vjrmk, f1) == 64, "layout of `(place: Place, v: Value)`");
_Static_assert(sizeof(gm_t6j9ipvj0d6k5) == 112 && _Alignof(gm_t6j9ipvj0d6k5) == 16 && offsetof(gm_t6j9ipvj0d6k5, f0) == 0 && offsetof(gm_t6j9ipvj0d6k5, f1) == 48 && offsetof(gm_t6j9ipvj0d6k5, f2) == 104, "layout of `(present: Value, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t7dcjsiqi95h3) == 80 && _Alignof(gm_t7dcjsiqi95h3) == 16 && offsetof(gm_t7dcjsiqi95h3, f0) == 0 && offsetof(gm_t7dcjsiqi95h3, f1) == 16, "layout of `(kind: Exit, v: ?Value)`");
_Static_assert(sizeof(gm_tecves66ek1ch) == 128 && _Alignof(gm_tecves66ek1ch) == 8 && offsetof(gm_tecves66ek1ch, f0) == 0 && offsetof(gm_tecves66ek1ch, f1) == 120, "layout of `?Scope`");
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
struct gm_fr_backtrace_name_q6ftfue {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_block_scope_e3cgusu {
    gm_frame h;
    gm_tnvlimrgaoadd ret;
};
struct gm_fr_bool_ty_kotvo8t {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_crosses_defer_f8sg8li {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_defer_body_avm7tau {
    gm_frame h;
    gm_tmqm4tk26rmca l2; /* d */
    gm_td7pkamr64l0c l4; /* saved */
    gm_b0_1 ret;
};
struct gm_fr_emit_ai8524o {
    gm_frame h;
    gm_tqgtd5gtgj65s l5; /* r */
    gm_tnvlimrgaoadd l6; /* popped */
    gm_tmqm4tk26rmca l8; /* d */
    gm_tnvlimrgaoadd l9; /* popped */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_empty_slice_4q8glfd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_93nt26c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fgfb5j0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fq8bhd7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lv6i4jh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_exit_label_oik4dtq {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_0dl6hna {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0gjpujh {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_2d30afk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_32n178h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4k8ifi5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5erjuiq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6fmdr06 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_7lru3c2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8p7u8pf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_8ps3g8c {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_dn5pqnq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ghr8adg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kknqfnf {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_rslrdtj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vfrm49j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_frame_name_stddmgg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fresh_5kokjmg {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_has_defer_l23mi72 {
    gm_frame h;
    gm_tubqsdh4i3i0g l3; /* x */
    uint8_t ret;
};
struct gm_fr_is_never_in5ftma {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_17uennd {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_void_vs2outo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_ghvav22 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_label_710oev4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_ladder_36amdbn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_br_6opqg08 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_defer_list_8u47fth {
    gm_frame h;
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_exit_at7k0b8 {
    gm_frame h;
    gm_tf8kfhcnval78 l2; /* v */
    gm_t7b7esi3n9r90 l7; /* x */
    gm_t7b7esi3n9r90 l10; /* x */
    gm_t7b7esi3n9r90 l19; /* x */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_lc_local_ty_h13d5e6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_lc_outline_body_3tbhs8l {
    gm_frame h;
    void * l0; /* c */
    void * l1; /* i */
    uint32_t l2; /* l */
    gm_b16_8 l4; /* body */
    void * l5; /* fg */
    uint32_t l7; /* fid */
    gm_t5o0tpv5jka2l l11; /* text */
    gm_t5o0tpv5jka2l ret;
};
struct gm_fr_lc_relabel_kqlr74m {
    gm_frame h;
    gm_tubqsdh4i3i0g l4; /* x */
    gm_b0_1 ret;
};
struct gm_fr_lc_with_on_42sauhk {
    gm_frame h;
    gm_t7b7esi3n9r90 l5; /* on */
    gm_tqgtd5gtgj65s l16; /* r0 */
    gm_tso83rjb3trih l17; /* ins */
    gm_tnvlimrgaoadd l26; /* rung */
    gm_tnvlimrgaoadd l27; /* popped */
    gm_tf0a9ejd8oemj l29; /* sp */
    gm_tqgtd5gtgj65s ret;
};
struct gm_fr_line_l6u87p9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_18bk901 {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_1rolpcl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_349v8tu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_3i1vegf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_5dh0opk {
    gm_frame h;
    gm_tud7oovfvnf43 l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_8452eed {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_9aejd94 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_a6aj1e8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_b0sb1ch {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_bi4h87v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_bpj1eli {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_f1jrb6n {
    gm_frame h;
    gm_tfeab279c16rr l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_jl1vuq9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_jr0k5jv {
    gm_frame h;
    gm_temv198mna2jp l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_mr2s60r {
    gm_frame h;
    gm_tif3elqk01bdl l1; /* args */
    gm_b0_1 ret;
};
struct gm_fr_linef_n1p06ei {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_njoe3l6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_o0258ot {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_q912sub {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_reujofp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_sno81jj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_ucgq081 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_linef_uu8i6ue {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_list_ns53od0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_rl2scuf {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ubba23m {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lit_install_69nm74e {
    gm_frame h;
    gm_tubqsdh4i3i0g l3; /* x */
    uint8_t ret;
};
struct gm_fr_pop_g2usrvd {
    gm_frame h;
    gm_tnvlimrgaoadd l2; /* x */
    gm_tecves66ek1ch ret;
};
struct gm_fr_pop_rq39oth {
    gm_frame h;
    gm_tmjaknujsf0ds ret;
};
struct gm_fr_pop_se21tqr {
    gm_frame h;
    gm_tso83rjb3trih l2; /* x */
    gm_t3sgnjno5kla9 ret;
};
struct gm_fr_ptr_bytes_eocneng {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_push_cej17f5 {
    gm_frame h;
    gm_tso83rjb3trih l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_fndhuqn {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_pcqb56b {
    gm_frame h;
    gm_tnvlimrgaoadd l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_cvgrcrj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_g4pe99b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hava8sb {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_restore_scopes_f62992p {
    gm_frame h;
    gm_td7pkamr64l0c l1; /* saved */
    gm_b0_1 ret;
};
struct gm_fr_safe_slice_len_tr8o01v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_set_aside_scopes_ho12if8 {
    gm_frame h;
    gm_td7pkamr64l0c l1; /* saved */
    gm_td7pkamr64l0c ret;
};
struct gm_fr_single_handler_jtt4kmg {
    gm_frame h;
    gm_tubqsdh4i3i0g l5; /* x */
    gm_tkgci6o4gktbf l6; /* h */
    gm_tve56d3t8b8jf ret;
};
struct gm_fr_slice_len_a3383br {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_slice_ptr_hojfgr5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_spec_candidate_s4f7s9u {
    gm_frame h;
    void * ret;
};
struct gm_fr_store_at7m90t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_target_ret_q7qjs0g {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_unit_8ekedsl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_ty_vgceilu {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_whole_adt2rgo {
    gm_frame h;
    gm_tftksr4op114e ret;
};
struct gm_fr_write_f1cbljc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_upr5k5n {
    gm_frame h;
    gm_b0_1 ret;
};
__attribute__((aligned(4))) gm_b16_8 gm_f_addr_of_hiaqkn0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_addr_of_hiaqkn0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_backtrace_name_of_aa66v2g(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_backtrace_name_q6ftfue(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_block_scope_e3cgusu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_c_string_n7h27b3(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_call_site_8n74to1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_call_site_8n74to1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_crosses_defer_f8sg8li(gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_cty_66ee0kf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_defer_body_avm7tau(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_defer_body_inner_v8ddaht(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_detached_nd71egs(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_closure a3);
__attribute__((aligned(4))) void gm_f_detached_nd71egs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_closure a3);
__attribute__((aligned(4))) void gm_f_emit_ai8524o(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4q8glfd(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_93nt26c(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fgfb5j0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fq8bhd7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lv6i4jh(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_scope_45ar5qv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_end_scope_45ar5qv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_exit_label_oik4dtq(uint32_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_fn_tag_okd90ep(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9805qtonbsag a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0dl6hna(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0dl6hna_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d30afk(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d30afk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4k8ifi5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4k8ifi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5erjuiq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fmdr06(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fmdr06_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8p7u8pf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8p7u8pf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ps3g8c(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ps3g8c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dn5pqnq(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dn5pqnq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ghr8adg(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ghr8adg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rslrdtj(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rslrdtj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_s2bvqvf(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_s2bvqvf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vfrm49j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vfrm49j_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_frame_field_nj8m22n(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_frame_field_nj8m22n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_frame_name_stddmgg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_frame_up_g8486eu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_frame_up_g8486eu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_5kokjmg(void * a0);
__attribute__((aligned(4))) void * gm_f_func_27r26el(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_func_27r26el_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_has_defer_l23mi72(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_indent_line_b3mckqa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_temp_rrllgdr(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_17uennd(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_void_vs2outo(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_with_label_rskslsd(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) uint8_t gm_f_is_with_label_rskslsd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_jump_pvnkvme(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_jump_pvnkvme_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tf5srh4mp4b3i a2);
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_label_710oev4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_label_710oev4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ladder_36amdbn(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ladder_36amdbn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_ladder_target_84n3aep(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_ladder_target_84n3aep_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_br_6opqg08(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_br_6opqg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lc_defer_list_8u47fth(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_defer_list_8u47fth_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_exit_at7k0b8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t7pnmbsgd9mnq a1, const void * a2);
__attribute__((aligned(4))) void gm_f_lc_exit_at7k0b8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t7pnmbsgd9mnq a1, const void * a2);
__attribute__((aligned(4))) void gm_f_lc_list_68nlptp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_lc_list_68nlptp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_lc_local_ty_h13d5e6(void * a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_lc_outline_body_3tbhs8l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_lc_outline_body_3tbhs8l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_relabel_kqlr74m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_relabel_kqlr74m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_safe_unwound_qnvu03j(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_val_vmqlov8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_val_vmqlov8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_lc_with_on_42sauhk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, const void * a5, gm_b16_8 a6);
__attribute__((aligned(4))) void gm_f_lc_with_on_42sauhk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, const void * a5, gm_b16_8 a6);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_18bk901(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_18bk901_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_1rolpcl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_1rolpcl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_349v8tu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_349v8tu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3i1vegf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3i1vegf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5dh0opk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5dh0opk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7afcl2l(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_7afcl2l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_8452eed(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_8452eed_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8vdfqma(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_8vdfqma_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9379f24(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_9379f24_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_98bumfm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_98bumfm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9aejd94(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9aejd94_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a6aj1e8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a6aj1e8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ah6ls4k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ah6ls4k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ao39327_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_b0sb1ch(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_b0sb1ch_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bi4h87v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bi4h87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bpj1eli(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bpj1eli_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_f1jrb6n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_f1jrb6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_fa323qa(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_fa323qa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ik6t5ta(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ik6t5ta_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jl1vuq9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jl1vuq9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jr0k5jv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jr0k5jv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ken17tm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_ken17tm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mr2s60r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mr2s60r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_n1p06ei(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_njoe3l6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_njoe3l6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o0258ot(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o0258ot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_q912sub(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_q912sub_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_reujofp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_slpvrc7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sno81jj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sno81jj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ucgq081(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ucgq081_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_vok2jbm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_linef_vok2jbm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) void gm_f_list_ns53od0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_rl2scuf(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ubba23m(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_lit_install_69nm74e(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_local_lv_m2jtf0n(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_local_lv_m2jtf0n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_g2usrvd(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_rq39oth(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_se21tqr(void *gm_out, void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_bytes_eocneng(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_cej17f5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_cej17f5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_fndhuqn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_g4pe99b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_g4pe99b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hava8sb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_is_err_11p8qlp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_res_is_err_11p8qlp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_restore_scopes_f62992p(void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_local_cap_babd36c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_local_cap_babd36c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_ptr_ts9m8if(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_ptr_ts9m8if_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_safe_store_mlnaclh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_safe_store_mlnaclh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_scan_defer_br_npckkuq(gm_b16_8 a0, uint32_t a1, uint8_t a2, void * a3);
inline __attribute__((aligned(4))) void gm_f_set_aside_scopes_ho12if8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tve56d3t8b8jf gm_f_single_handler_jtt4kmg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void * gm_f_spec_candidate_s4f7s9u(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_src_loc_lrhtj7i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_start_exit_m57dnn5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_start_exit_m57dnn5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_store_at7m90t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_store_at7m90t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_target_ret_q7qjs0g(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_target_ret_q7qjs0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_tmp_uohsptq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_whole_adt2rgo(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_with_scope_o670qbc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_with_scope_o670qbc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_f1cbljc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_f1cbljc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_jog5i62_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_upr5k5n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_upr5k5n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vq1ifl4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_vq1ifl4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1, void * a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_zero_tlk13aa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_zero_tlk13aa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern const gm_cgsmfcq937e_10_t gm_cgsmfcq937e_10[1] __attribute__((aligned(8)));
extern const uint8_t gm_s02uuedsru1qu[9];
extern const uint8_t gm_s04qus0luoga5[5];
extern const uint8_t gm_s10iv34fu7qe7[3];
extern const uint8_t gm_s1k3lfare8sei[4];
extern const uint8_t gm_s1qfo73r5cemc[64];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s389kh4hkfd99[6];
extern const uint8_t gm_s3h0nu57fkvj0[83];
extern const uint8_t gm_s4pru1na1k33s[3];
extern const uint8_t gm_s4s2nr1qc94po[17];
extern const uint8_t gm_s5ie9tn1qnf6v[9];
extern const uint8_t gm_s5k0s6vffccsf[9];
extern const uint8_t gm_s60eo1gv73iic[5];
extern const uint8_t gm_s786jcaabani0[33];
extern const uint8_t gm_s7bqfholfgtfq[13];
extern const uint8_t gm_s7hi4f3a8v74u[13];
extern const uint8_t gm_s8pfpkocrh9h6[4];
extern const uint8_t gm_sa65ola9dm4t8[8];
extern const uint8_t gm_sa8mbp35lh2ts[84];
extern const uint8_t gm_sacp1c443ht6i[39];
extern const uint8_t gm_saja5hcbljm83[5];
extern const uint8_t gm_sarrh8sv3tpht[32];
extern const uint8_t gm_sb8kl54a499bf[7];
extern const uint8_t gm_sbk9dggcntbu6[100];
extern const uint8_t gm_sbogjvj4tk89h[37];
extern const uint8_t gm_scfb66ogf0spa[19];
extern const uint8_t gm_scq4euv50rrhr[61];
extern const uint8_t gm_sdaa8126ol6i3[25];
extern const uint8_t gm_sdh972jtp7aqn[14];
extern const uint8_t gm_sf8e06i5juo6a[29];
extern const uint8_t gm_sg0d2oq6ikvj8[28];
extern const uint8_t gm_sg79s08t0g5g9[34];
extern const uint8_t gm_sh1e27cf0k9if[6];
extern const uint8_t gm_sh40na9qbga3l[2];
extern const uint8_t gm_shh35vtq9t5v9[17];
extern const uint8_t gm_si2pj4mpn1kn5[11];
extern const uint8_t gm_sicgmpca63jln[2];
extern const uint8_t gm_sjibpf3glbc54[9];
extern const uint8_t gm_skf0mm42l0tsk[17];
extern const uint8_t gm_sl6fvbluu7spr[26];
extern const uint8_t gm_smr5ddngcjuao[19];
extern const uint8_t gm_snc8fbp1a7m98[31];
extern const uint8_t gm_sp1frir5agceh[99];
extern const uint8_t gm_sp4426g665gvh[53];
extern const uint8_t gm_sp9i9tubgmd3s[21];
extern const uint8_t gm_spv9v3qqhtvr3[12];
extern const uint8_t gm_sqlqubis691m5[66];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srckqq23s76kk95[];
extern const char gm_srcmok80ho8hh01[];
extern const char gm_srcoa5tg48qb85s[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ss0655is3cth3[53];
extern const uint8_t gm_ss3kah49g222u[33];
extern const uint8_t gm_ss3op0i298nem[69];
extern const uint8_t gm_ssift49n290vj[5];
extern const uint8_t gm_ssoop4uttr1t0[43];
extern const uint8_t gm_stb0ck7v8hutn[8];
extern const uint8_t gm_stol2i9gi9a35[18];
extern const uint8_t gm_stuj0mv5nl55t[4];
extern const uint8_t gm_su70l0sh894sa[33];
extern const uint8_t gm_su7ofilkdis5t[12];
extern const uint8_t gm_sv89ta651gq7u[20];
extern const gm_tmpl gm_tpl2f9qqcjkh29p;
extern const gm_tmpl gm_tpl328oas8hh4jg;
extern const gm_tmpl gm_tpl4auv8p2j34k5;
extern const gm_tmpl gm_tpl4iu2nfn1okgb;
extern const gm_tmpl gm_tpl4ivrecg9ncdu;
extern const gm_tmpl gm_tpl4upfck3qu2er;
extern const gm_tmpl gm_tpl5h4mc65ti3jt;
extern const gm_tmpl gm_tpl5opkscth21e3;
extern const gm_tmpl gm_tpl61n2hscg0et2;
extern const gm_tmpl gm_tpl896mu4np77il;
extern const gm_tmpl gm_tpl8ptl55ago227;
extern const gm_tmpl gm_tplaqje7ooa5hcl;
extern const gm_tmpl gm_tplb05kqqtmbu7v;
extern const gm_tmpl gm_tplb5ldvki5nntc;
extern const gm_tmpl gm_tplbahlus43pmvm;
extern const gm_tmpl gm_tplbo11j4rgqkb3;
extern const gm_tmpl gm_tplbu8sthucqj1b;
extern const gm_tmpl gm_tpld5inhq0v5s9r;
extern const gm_tmpl gm_tple6jpca094i2j;
extern const gm_tmpl gm_tplenbiibap8tk7;
extern const gm_tmpl gm_tplf3en286s8fa5;
extern const gm_tmpl gm_tplgs2l60s65hm3;
extern const gm_tmpl gm_tplgt6vkfjdh8cd;
extern const gm_tmpl gm_tplk34ojqiaho84;
extern const gm_tmpl gm_tplka0n288r3ccr;
extern const gm_tmpl gm_tplka8uag807gql;
extern const gm_tmpl gm_tplmvdorhbvm2qt;
extern const gm_tmpl gm_tplneb8585d50a4;
extern const gm_tmpl gm_tplovoda71kp04v;
extern const gm_tmpl gm_tplptgaia3s19c9;
extern const gm_tmpl gm_tplqci9e677opav;
extern const gm_tmpl gm_tplqhugo4i82obv;
extern const gm_tmpl gm_tplr976guo57cat;
extern const gm_tmpl gm_tplru5t7oahrjah;
extern const gm_tmpl gm_tpls19nuda8st36;
extern const gm_tmpl gm_tplu4465vjgoqre;
extern const gm_tmpl gm_tpluttgpct24aib;
extern const gm_tmpl gm_tplvhqm2e81i4ob;
extern const gm_tmpl gm_tplvj9n0kinsqlj;
extern const gm_tmpl gm_tplvl934cbimi46;
inline __attribute__((aligned(4))) void gm_f_backtrace_name_q6ftfue(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_backtrace_name_q6ftfue F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint32_t t4 = gm_l1;
    gm_f_backtrace_name_of_aa66v2g((void *)&(*(gm_th2lqbo77pvsc *)gm_out), (void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) void gm_f_block_scope_e3cgusu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_block_scope_e3cgusu F;
    void * gm_l0; /* fg */
    void * gm_l1; /* inst */
    GM_STACK_CHECK(&F, 124u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tbf8u1b86cgmi t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)0ULL));
    uint32_t t4 = gm_f_fresh_5kokjmg(t2);
    gm_trqfvmjtt4sij t5;
    gm_f_list_rl2scuf((void *)&t5, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l1;
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tnvlimrgaoadd *)gm_out) + 52, 0);
    GM_ST(gm_tbf8u1b86cgmi, ((uint8_t *)&(*(gm_tnvlimrgaoadd *)gm_out) + 0), t3);
    GM_ST(uint32_t, ((uint8_t *)&(*(gm_tnvlimrgaoadd *)gm_out) + 48), t4);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tnvlimrgaoadd *)gm_out) + 56), t5);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tnvlimrgaoadd *)gm_out) + 96), ((uint64_t)0ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_tnvlimrgaoadd *)gm_out) + 104), t6);
    GM_ST(void *, ((uint8_t *)&(*(gm_tnvlimrgaoadd *)gm_out) + 112), ((void *)0));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_kotvo8t F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_kotvo8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_kotvo8t F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_f_bool_ty_pn2p277_sso7d0d((void *)NULL, cx, NULL, t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_crosses_defer_f8sg8li(gm_b16_8 a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_crosses_defer_f8sg8li F;
    gm_b16_8 gm_l0; /* insts */
    uint32_t gm_l1; /* l */
    gm_toh0ootodhjue gm_l2; /* found */
    GM_STACK_CHECK(&F, 63u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    uint8_t gm_l4;
    gm_toh0ootodhjue t2;
    GM_ST(uint8_t, ((uint8_t *)&t2 + 0), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&t2 + 1), ((uint8_t)0));
    GM_ST(uint8_t, ((uint8_t *)&t2 + 2), ((uint8_t)0));
    gm_l2 = t2;
    gm_b16_8 t3 = gm_l0;
    uint32_t t4 = gm_l1;
    void * t5 = (void *)((uint8_t *)&gm_l2);
    gm_f_scan_defer_br_npckkuq(t3, t4, ((uint8_t)0), t5);
    uint8_t t6 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
    if (t6) {
        uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 1));
        gm_l4 = t7;
    } else {
        gm_l4 = ((uint8_t)0);
    }
    uint8_t t8 = gm_l4;
    if (t8) {
        gm_l3 = ((uint8_t)1);
    } else {
        uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 2));
        gm_l3 = t9;
    }
    uint8_t t10 = gm_l3;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_defer_body_avm7tau(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, uint8_t a3) {
    struct gm_fr_defer_body_avm7tau F;
    void * gm_l0; /* fg */
    gm_th2lqbo77pvsc gm_l1; /* guard */
    uint8_t gm_l3; /* unwinding */
    GM_STACK_CHECK(&F, 58u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        gm_f_set_aside_scopes_ho12if8((void *)&F.l4, (void *)NULL, cx, NULL, t2);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t3 = gm_l0;
        uint8_t t4 = gm_l3;
        gm_b0_1 t5 = gm_f_defer_body_inner_v8ddaht((void *)NULL, cx, NULL, t3, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l1)), &(*(gm_tmqm4tk26rmca *)((uint8_t *)a2)), t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t6 = gm_l0;
        gm_f_restore_scopes_f62992p(t6, &(*(gm_td7pkamr64l0c *)((uint8_t *)&F.l4)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_4q8glfd(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_4q8glfd F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_93nt26c(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_93nt26c F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fgfb5j0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fgfb5j0 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fq8bhd7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fq8bhd7 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lv6i4jh(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lv6i4jh F;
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
inline __attribute__((aligned(4))) uint32_t gm_f_exit_label_oik4dtq(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_exit_label_oik4dtq F;
    uint32_t gm_l0; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 20u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t2 = gm_l0;
    uint32_t r3; bool o4 = __builtin_add_overflow(((uint32_t)1073741824ULL), t2, &r3);
    if (o4) gm_trap("integer overflow in `+`", gm_srcoa5tg48qb85s, 316, 36);
    uint32_t t5 = r3;
    F.ret = t5;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0dl6hna(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_0dl6hna F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8pfpkocrh9h6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplru5t7oahrjah), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0dl6hna_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_0dl6hna F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s8pfpkocrh9h6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplru5t7oahrjah), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0gjpujh F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl6fvbluu7spr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl4upfck3qu2er), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gjpujh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0gjpujh F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl6fvbluu7spr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(25));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpl4upfck3qu2er), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d30afk(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_2d30afk F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saja5hcbljm83));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2f9qqcjkh29p), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_2d30afk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_2d30afk F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_saja5hcbljm83));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl2f9qqcjkh29p), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_32n178h_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_32n178h F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s4pru1na1k33s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplk34ojqiaho84), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4k8ifi5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4k8ifi5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stuj0mv5nl55t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf3en286s8fa5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4k8ifi5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_4k8ifi5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stuj0mv5nl55t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplf3en286s8fa5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5erjuiq(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_5erjuiq F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stb0ck7v8hutn));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplptgaia3s19c9), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fmdr06(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6fmdr06 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s786jcaabani0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplenbiibap8tk7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fmdr06_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6fmdr06 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s786jcaabani0));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplenbiibap8tk7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7lru3c2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stol2i9gi9a35));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvj9n0kinsqlj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7lru3c2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7lru3c2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_stol2i9gi9a35));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(17));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvj9n0kinsqlj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8p7u8pf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8p7u8pf F;
    gm_t5hdnnftkup6m gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdh972jtp7aqn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_s2bvqvf((void *)NULL, cx, NULL, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a0)), ((void *)&gm_tpl5opkscth21e3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8p7u8pf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_8p7u8pf F;
    gm_t5hdnnftkup6m gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdh972jtp7aqn));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_s2bvqvf_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a0)), ((void *)&gm_tpl5opkscth21e3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ps3g8c(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_8ps3g8c F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s60eo1gv73iic));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluttgpct24aib), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_8ps3g8c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_8ps3g8c F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s60eo1gv73iic));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpluttgpct24aib), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dn5pqnq(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_dn5pqnq F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssift49n290vj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplaqje7ooa5hcl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_dn5pqnq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_dn5pqnq F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssift49n290vj));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplaqje7ooa5hcl), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ghr8adg(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ghr8adg F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sa65ola9dm4t8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgt6vkfjdh8cd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ghr8adg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ghr8adg F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sa65ola9dm4t8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgt6vkfjdh8cd), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kknqfnf F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0d2oq6ikvj8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpld5inhq0v5s9r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kknqfnf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kknqfnf F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg0d2oq6ikvj8));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tpld5inhq0v5s9r), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rslrdtj(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_rslrdtj F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s389kh4hkfd99));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvhqm2e81i4ob), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_rslrdtj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_rslrdtj F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s389kh4hkfd99));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvhqm2e81i4ob), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vfrm49j(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vfrm49j F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf8e06i5juo6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl896mu4np77il), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vfrm49j_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vfrm49j F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sf8e06i5juo6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl896mu4np77il), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_frame_name_stddmgg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_frame_name_stddmgg F;
    void * gm_l0; /* g */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_t9805qtonbsag t4;
    memset(&t4, 0, sizeof t4);
    gm_b16_8 t5 = gm_f_fn_tag_okd90ep((void *)NULL, cx, NULL, t2, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t6;
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
    gm_b16_8 t7 = gm_f_format_5erjuiq((void *)NULL, cx, NULL, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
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
inline __attribute__((aligned(4))) uint32_t gm_f_fresh_5kokjmg(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fresh_5kokjmg F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK_SHALLOW(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 176));
    uint32_t r5; bool o6 = __builtin_add_overflow(t4, ((uint32_t)1ULL), &r5);
    if (o6) gm_trap("integer overflow in `+`", gm_srcmok80ho8hh01, 540, 5);
    uint32_t t7 = r5;
    GM_ST(uint32_t, (((uint8_t *)t2) + 176), t7);
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t9) + 320));
    uint32_t r11; bool o12 = __builtin_add_overflow(t10, ((uint32_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srcmok80ho8hh01, 541, 5);
    uint32_t t13 = r11;
    GM_ST(uint32_t, (((uint8_t *)t8) + 320), t13);
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 176));
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_never_in5ftma(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_never_in5ftma F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_tlehlk3mrhb8h t6;
    gm_f_kind_jcnt4hm((void *)&t6, t4, GM_CONV(gm_csguankko4lmhd, t5));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)5ULL)));
    gm_tlehlk3mrhb8h t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)5ULL));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_17uennd(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unit_17uennd F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 43u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_unit_n83ttnb(t4, GM_CONV(gm_csguankko4lmhd, t5));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_void_vs2outo(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_void_vs2outo F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 42u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    uint8_t t4 = gm_f_is_unit_17uennd(t2, GM_CONV(gm_csguankko4lmhd, t3));
    if (t4) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        uint8_t t7 = gm_f_is_never_in5ftma(t5, GM_CONV(gm_csguankko4lmhd, t6));
        gm_l2 = t7;
    }
    uint8_t t8 = gm_l2;
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_ghvav22(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_ghvav22 F;
    void * gm_l0; /* ty */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_label_710oev4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_label_710oev4 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 128);
    gm_b16_8 t4 = gm_l1;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b0_1 t6 = gm_f_write_f1cbljc((void *)NULL, cx, NULL, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_label_710oev4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_label_710oev4 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* name */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 128);
    gm_b16_8 t4 = gm_l1;
    gm_tnpifv20irnph t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
    gm_b0_1 t6 = gm_f_write_f1cbljc_sso7d0d((void *)NULL, cx, NULL, t3, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ladder_36amdbn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_ladder_36amdbn F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* target */
    gm_tf5srh4mp4b3i gm_l2; /* scope */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tj64ui6kruni6 gm_l3;
    void * t2 = gm_l0;
    gm_f_ladder_target_84n3aep((void *)&gm_l3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
    gm_l1 = t3;
    gm_tf5srh4mp4b3i t4 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)&gm_l3) + 16));
    gm_l2 = t4;
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7 = gm_l2;
    gm_b0_1 t8 = gm_f_jump_pvnkvme((void *)NULL, cx, NULL, t5, t6, t7);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_ladder_36amdbn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_ladder_36amdbn F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* target */
    gm_tf5srh4mp4b3i gm_l2; /* scope */
    GM_STACK_CHECK(&F, 152u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tj64ui6kruni6 gm_l3;
    void * t2 = gm_l0;
    gm_f_ladder_target_84n3aep_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
    gm_l1 = t3;
    gm_tf5srh4mp4b3i t4 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)&gm_l3) + 16));
    gm_l2 = t4;
    void * t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7 = gm_l2;
    gm_b0_1 t8 = gm_f_jump_pvnkvme_sso7d0d((void *)NULL, cx, NULL, t5, t6, t7);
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
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_lc_local_ty_h13d5e6(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_local_ty_h13d5e6 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* l */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    void * t4 = GM_LD(void *, (((uint8_t *)t3) + 8));
    uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)t3) + 8) + 8));
    uint32_t t6 = gm_l1;
    if ((uintptr_t)t6 >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)t6, t5, gm_srcoa5tg48qb85s, 476, 46);
    gm_t88rcucg1b7uk t7 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t4) + (uintptr_t)t6 * 32));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_line_l6u87p9 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b0_1 t3 = gm_f_indent_line_b3mckqa((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 128);
    gm_b16_8 t6 = gm_l1;
    gm_b0_1 t7 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 128);
    gm_b0_1 t10 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t9, ((uint8_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_line_l6u87p9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_line_l6u87p9 F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* s */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_b0_1 t3 = gm_f_indent_line_b3mckqa_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 128);
    gm_b16_8 t6 = gm_l1;
    gm_b0_1 t7 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 128);
    gm_b0_1 t10 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t9, ((uint8_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_18bk901(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_18bk901 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sacp1c443ht6i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b0_1 t4 = gm_f_linef_ah6ls4k((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl61n2hscg0et2), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_18bk901_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_18bk901 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sacp1c443ht6i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b0_1 t4 = gm_f_linef_ah6ls4k_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tpl61n2hscg0et2), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_1rolpcl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_1rolpcl F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp9i9tubgmd3s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b0_1 t4 = gm_f_linef_ken17tm((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplbahlus43pmvm), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_1rolpcl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_1rolpcl F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp9i9tubgmd3s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b0_1 t4 = gm_f_linef_ken17tm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplbahlus43pmvm), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_349v8tu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_349v8tu F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqlqubis691m5));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(65));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplneb8585d50a4), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_349v8tu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_349v8tu F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sqlqubis691m5));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(65));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplneb8585d50a4), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3i1vegf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_3i1vegf F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp1frir5agceh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(98));
    gm_b0_1 t4 = gm_f_linef_ken17tm((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl4ivrecg9ncdu), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_3i1vegf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_3i1vegf F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp1frir5agceh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(98));
    gm_b0_1 t4 = gm_f_linef_ken17tm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl4ivrecg9ncdu), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5dh0opk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_5dh0opk F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scq4euv50rrhr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b0_1 t4 = gm_f_linef_98bumfm((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tplr976guo57cat), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_5dh0opk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_5dh0opk F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scq4euv50rrhr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(60));
    gm_b0_1 t4 = gm_f_linef_98bumfm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a1)), ((void *)&gm_tplr976guo57cat), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_8452eed(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_8452eed F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp4426g665gvh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_ken17tm((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplovoda71kp04v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_8452eed_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_8452eed F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sp4426g665gvh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_ken17tm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplovoda71kp04v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9aejd94(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_9aejd94 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7bqfholfgtfq));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5h4mc65ti3jt), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_9aejd94_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_9aejd94 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s7bqfholfgtfq));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(12));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl5h4mc65ti3jt), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a6aj1e8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_a6aj1e8 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shh35vtq9t5v9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b0_1 t4 = gm_f_linef_fa323qa((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl328oas8hh4jg), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_a6aj1e8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_a6aj1e8 F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shh35vtq9t5v9));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b0_1 t4 = gm_f_linef_fa323qa_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl328oas8hh4jg), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_b0sb1ch(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_b0sb1ch F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su70l0sh894sa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b0_1 t4 = gm_f_linef_fa323qa((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplqhugo4i82obv), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_b0sb1ch_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_b0sb1ch F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su70l0sh894sa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b0_1 t4 = gm_f_linef_fa323qa_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplqhugo4i82obv), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bi4h87v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_bi4h87v F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sdaa8126ol6i3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(24));
    gm_b0_1 t5 = gm_f_linef_9379f24((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplgs2l60s65hm3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bi4h87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_bi4h87v F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sdaa8126ol6i3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(24));
    gm_b0_1 t5 = gm_f_linef_9379f24_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplgs2l60s65hm3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bpj1eli(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bpj1eli F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1qfo73r5cemc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b0_1 t4 = gm_f_linef_ik6t5ta((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplka8uag807gql), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_bpj1eli_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_bpj1eli F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1qfo73r5cemc));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b0_1 t4 = gm_f_linef_ik6t5ta_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplka8uag807gql), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_f1jrb6n(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_f1jrb6n F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scfb66ogf0spa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_linef_ao39327((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplb5ldvki5nntc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_f1jrb6n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_f1jrb6n F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scfb66ogf0spa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
    gm_b0_1 t4 = gm_f_linef_ao39327_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tfeab279c16rr *)((uint8_t *)a1)), ((void *)&gm_tplb5ldvki5nntc), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jl1vuq9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_jl1vuq9 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s3h0nu57fkvj0));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(82));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplqci9e677opav), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jl1vuq9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_jl1vuq9 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s3h0nu57fkvj0));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(82));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplqci9e677opav), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jr0k5jv(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_jr0k5jv F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbk9dggcntbu6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(99));
    gm_b0_1 t4 = gm_f_linef_vok2jbm((void *)NULL, cx, NULL, t2, &(*(gm_temv198mna2jp *)((uint8_t *)a1)), ((void *)&gm_tplb05kqqtmbu7v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_jr0k5jv_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_jr0k5jv F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbk9dggcntbu6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(99));
    gm_b0_1 t4 = gm_f_linef_vok2jbm_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_temv198mna2jp *)((uint8_t *)a1)), ((void *)&gm_tplb05kqqtmbu7v), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mr2s60r(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_mr2s60r F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss0655is3cth3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_ik6t5ta((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplmvdorhbvm2qt), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_mr2s60r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_mr2s60r F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss0655is3cth3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(52));
    gm_b0_1 t4 = gm_f_linef_ik6t5ta_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tif3elqk01bdl *)((uint8_t *)a1)), ((void *)&gm_tplmvdorhbvm2qt), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_n1p06ei(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_n1p06ei F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssoop4uttr1t0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(42));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tpl4auv8p2j34k5), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_njoe3l6(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_njoe3l6 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5k0s6vffccsf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbu8sthucqj1b), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_njoe3l6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_njoe3l6 F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5k0s6vffccsf));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(8));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbu8sthucqj1b), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o0258ot(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_o0258ot F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sarrh8sv3tpht));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b0_1 t4 = gm_f_linef_fa323qa((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplvl934cbimi46), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_o0258ot_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_o0258ot F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sarrh8sv3tpht));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b0_1 t4 = gm_f_linef_fa323qa_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tplvl934cbimi46), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_q912sub(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_q912sub F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_spv9v3qqhtvr3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbo11j4rgqkb3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_q912sub_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_q912sub F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_spv9v3qqhtvr3));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(11));
    gm_b0_1 t5 = gm_f_linef_7afcl2l_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplbo11j4rgqkb3), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_reujofp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_reujofp F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sa8mbp35lh2ts));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(83));
    gm_b0_1 t5 = gm_f_linef_7afcl2l((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplu4465vjgoqre), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sno81jj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_sno81jj F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sg79s08t0g5g9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(33));
    gm_b0_1 t5 = gm_f_linef_9379f24((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplka0n288r3ccr), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_sno81jj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_linef_sno81jj F;
    void * gm_l0; /* fg */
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sg79s08t0g5g9));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(33));
    gm_b0_1 t5 = gm_f_linef_9379f24_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tplka0n288r3ccr), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ucgq081(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ucgq081 F;
    void * gm_l0; /* fg */
    gm_tommf4j9upomc gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su7ofilkdis5t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_linef_8vdfqma((void *)NULL, cx, NULL, t2, &(*(gm_tommf4j9upomc *)((uint8_t *)a1)), ((void *)&gm_tpl4iu2nfn1okgb), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_ucgq081_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_ucgq081 F;
    void * gm_l0; /* fg */
    gm_tommf4j9upomc gm_l1; /* args */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_su7ofilkdis5t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(11));
    gm_b0_1 t4 = gm_f_linef_8vdfqma_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_tommf4j9upomc *)((uint8_t *)a1)), ((void *)&gm_tpl4iu2nfn1okgb), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_uu8i6ue F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5ie9tn1qnf6v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_linef_slpvrc7((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_linef_uu8i6ue_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_linef_uu8i6ue F;
    void * gm_l0; /* fg */
    gm_t6j6smj7qoctu gm_l1; /* args */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5ie9tn1qnf6v));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b0_1 t4 = gm_f_linef_slpvrc7_sso7d0d((void *)NULL, cx, NULL, t2, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a1)), ((void *)&gm_tple6jpca094i2j), t3);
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
inline __attribute__((aligned(4))) void gm_f_list_ns53od0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ns53od0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_93nt26c();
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
inline __attribute__((aligned(4))) void gm_f_list_rl2scuf(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_rl2scuf F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_4q8glfd();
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
inline __attribute__((aligned(4))) void gm_f_list_ubba23m(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ubba23m F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lv6i4jh();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_g2usrvd(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_g2usrvd F;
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
        memset(&(*(gm_tecves66ek1ch *)gm_out), 0, sizeof (*(gm_tecves66ek1ch *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 120), 120);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 120)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tnvlimrgaoadd t27 = GM_LD(gm_tnvlimrgaoadd, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tecves66ek1ch *)gm_out) + 121, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tecves66ek1ch *)gm_out) + 122, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tecves66ek1ch *)gm_out) + 124, 0);
        GM_ST(gm_tnvlimrgaoadd, ((uint8_t *)&(*(gm_tecves66ek1ch *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tecves66ek1ch *)gm_out))[120] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_rq39oth(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_rq39oth F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t1opl54lmn5nv gm_l2; /* x */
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
        memset(&(*(gm_tmjaknujsf0ds *)gm_out), 0, sizeof (*(gm_tmjaknujsf0ds *)gm_out));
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
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t13 * 24), 24);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 24)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_t1opl54lmn5nv t27 = GM_LD(gm_t1opl54lmn5nv, ((uint8_t *)&gm_l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tmjaknujsf0ds *)gm_out) + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tmjaknujsf0ds *)gm_out) + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tmjaknujsf0ds *)gm_out) + 28, 0);
        GM_ST(gm_t1opl54lmn5nv, ((uint8_t *)&(*(gm_tmjaknujsf0ds *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tmjaknujsf0ds *)gm_out))[24] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_se21tqr(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_se21tqr F;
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
        memset(&(*(gm_t3sgnjno5kla9 *)gm_out), 0, sizeof (*(gm_t3sgnjno5kla9 *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 64), 64);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 64)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tso83rjb3trih t27 = GM_LD(gm_tso83rjb3trih, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t3sgnjno5kla9 *)gm_out) + 65, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t3sgnjno5kla9 *)gm_out) + 66, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t3sgnjno5kla9 *)gm_out) + 68, 0);
        GM_ST(gm_tso83rjb3trih, ((uint8_t *)&(*(gm_t3sgnjno5kla9 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_t3sgnjno5kla9 *)gm_out))[64] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_bytes_eocneng(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_bytes_eocneng F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 8) + 8));
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_cej17f5(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_cej17f5 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fq8bhd7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_g4pe99b((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_cej17f5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_cej17f5 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fq8bhd7();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_g4pe99b_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 64), ((uint8_t *)a1), 64);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_fndhuqn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_fndhuqn F;
    void * gm_l0; /* l */
    gm_t1opl54lmn5nv gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fgfb5j0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hava8sb((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 24), ((uint8_t *)a1), 24);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pcqb56b F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lv6i4jh();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cvgrcrj((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)&F.l1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_pcqb56b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_pcqb56b F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lv6i4jh();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_cvgrcrj_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)&F.l1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cvgrcrj F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_cvgrcrj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_cvgrcrj F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_g4pe99b(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_g4pe99b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_g4pe99b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_g4pe99b F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hava8sb(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hava8sb F;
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
inline __attribute__((aligned(4))) void gm_f_restore_scopes_f62992p(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_scopes_f62992p F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        memmove((((uint8_t *)t2) + 184), ((uint8_t *)a1), 40);
    }
    {
        void * t3 = gm_l0;
        memmove((((uint8_t *)t3) + 328), (((uint8_t *)a1) + 40), 40);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_safe_slice_len_tr8o01v F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    uint8_t t3 = gm_f_is_temp_rrllgdr(t2);
    if (t3) {
        gm_b16_8 t4 = gm_l2;
        gm_l3 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        gm_b16_8 t7 = gm_l2;
        gm_b16_8 t8 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t8;
    }
    gm_b16_8 t9 = gm_l3;
    void * t10 = gm_l0;
    uint64_t t11 = gm_f_ptr_bytes_eocneng(t10);
    gm_t3877pk7lv748 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t9);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_kknqfnf((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_slice_len_tr8o01v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_safe_slice_len_tr8o01v F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* v */
    gm_b16_8 gm_l3; /* n */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    uint8_t t3 = gm_f_is_temp_rrllgdr(t2);
    if (t3) {
        gm_b16_8 t4 = gm_l2;
        gm_l3 = t4;
    } else {
        void * t5 = gm_l0;
        gm_t88rcucg1b7uk t6 = gm_l1;
        gm_b16_8 t7 = gm_l2;
        gm_b16_8 t8 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t5, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l3 = t8;
    }
    gm_b16_8 t9 = gm_l3;
    void * t10 = gm_l0;
    uint64_t t11 = gm_f_ptr_bytes_eocneng(t10);
    gm_t3877pk7lv748 t12;
    GM_ST(gm_b16_8, ((uint8_t *)&t12 + 0), t9);
    GM_ST(uint64_t, ((uint8_t *)&t12 + 16), t11);
    gm_b16_8 t13 = gm_f_format_kknqfnf_sso7d0d((void *)NULL, cx, NULL, &t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)&t13));
    F.ret = t14;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_set_aside_scopes_ho12if8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_set_aside_scopes_ho12if8 F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 200u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        void * t3 = gm_l0;
        gm_trqfvmjtt4sij t4 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t2) + 184));
        gm_trqfvmjtt4sij t5 = GM_LD(gm_trqfvmjtt4sij, (((uint8_t *)t3) + 328));
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 0), t4);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&F.l1 + 40), t5);
    }
    {
        void * t6 = gm_l0;
        gm_trqfvmjtt4sij t7;
        gm_f_list_ubba23m((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t6) + 184), t7);
    }
    {
        void * t8 = gm_l0;
        gm_trqfvmjtt4sij t9;
        gm_f_list_ns53od0((void *)&t9, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t8) + 328), t9);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 80);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_slice_len_a3383br F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* addr */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = gm_f_ptr_bytes_eocneng(t3);
    gm_t3877pk7lv748 t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&t5 + 16), t4);
    gm_b16_8 t6 = gm_f_format_0gjpujh((void *)NULL, cx, NULL, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_len_a3383br_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_slice_len_a3383br F;
    void * gm_l0; /* fg */
    gm_b16_8 gm_l1; /* addr */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = gm_f_ptr_bytes_eocneng(t3);
    gm_t3877pk7lv748 t5;
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&t5 + 16), t4);
    gm_b16_8 t6 = gm_f_format_0gjpujh_sso7d0d((void *)NULL, cx, NULL, &t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_slice_ptr_hojfgr5 F;
    gm_b16_8 gm_l0; /* addr */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_7lru3c2((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_slice_ptr_hojfgr5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_slice_ptr_hojfgr5 F;
    gm_b16_8 gm_l0; /* addr */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_7lru3c2_sso7d0d((void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_store_at7m90t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_store_at7m90t F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* addr */
    gm_b16_8 gm_l3; /* v */
    gm_b16_8 gm_l4; /* c */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_cty_66ee0kf((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_l4;
    gm_b16_8 t9 = gm_l2;
    gm_b16_8 t10 = gm_l3;
    gm_tfeab279c16rr t11;
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t8);
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t9);
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 32), t10);
    gm_b0_1 t12 = gm_f_linef_f1jrb6n((void *)NULL, cx, NULL, t7, &t11);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_store_at7m90t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_store_at7m90t F;
    void * gm_l0; /* fg */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_b16_8 gm_l2; /* addr */
    gm_b16_8 gm_l3; /* v */
    gm_b16_8 gm_l4; /* c */
    GM_STACK_CHECK(&F, 208u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_b16_8 t6 = gm_f_cty_66ee0kf_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t6;
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_l4;
    gm_b16_8 t9 = gm_l2;
    gm_b16_8 t10 = gm_l3;
    gm_tfeab279c16rr t11;
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t8);
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t9);
    GM_ST(gm_b16_8, ((uint8_t *)&t11 + 32), t10);
    gm_b0_1 t12 = gm_f_linef_f1jrb6n_sso7d0d((void *)NULL, cx, NULL, t7, &t11);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_target_ret_q7qjs0g(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_target_ret_q7qjs0g F;
    void * gm_l0; /* fg */
    uint32_t gm_l1; /* levels */
    uint32_t gm_l2; /* f */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tommf4j9upomc gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_f_frame_up_g8486eu((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 16));
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    uint32_t t8 = gm_l2;
    void * t9 = gm_f_func_27r26el((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t9) + 64));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_target_ret_q7qjs0g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_target_ret_q7qjs0g F;
    void * gm_l0; /* fg */
    uint32_t gm_l1; /* levels */
    uint32_t gm_l2; /* f */
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tommf4j9upomc gm_l3;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_f_frame_up_g8486eu_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 16));
    gm_l2 = t4;
    void * t5 = gm_l0;
    void * t6 = GM_LD(void *, ((uint8_t *)t5));
    void * t7 = GM_LD(void *, ((uint8_t *)t6));
    uint32_t t8 = gm_l2;
    void * t9 = gm_f_func_27r26el_sso7d0d((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t9) + 64));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_8ekedsl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = (void *)(((uint8_t *)t4) + 8);
    gm_t88rcucg1b7uk t6 = gm_f_unit_ty_vgceilu((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = gm_f_zero_tlk13aa((void *)NULL, cx, NULL, t2, t6);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_8ekedsl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_8ekedsl F;
    void * gm_l0; /* fg */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    void * t5 = (void *)(((uint8_t *)t4) + 8);
    gm_t88rcucg1b7uk t6 = gm_f_unit_ty_vgceilu_sso7d0d((void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t7 = gm_f_zero_tlk13aa_sso7d0d((void *)NULL, cx, NULL, t2, t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ty_vgceilu F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_ty_vgceilu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_ty_vgceilu F;
    void * gm_l0; /* ty */
    GM_STACK_CHECK(&F, 44u);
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
inline __attribute__((aligned(4))) void gm_f_whole_adt2rgo(void *gm_out, gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_whole_adt2rgo F;
    gm_b16_8 gm_l0; /* name */
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e_10));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tftksr4op114e *)gm_out) + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tftksr4op114e *)gm_out) + 16), t3);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tftksr4op114e *)gm_out) + 32), ((uint64_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_f1cbljc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_f1cbljc F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sh1e27cf0k9if));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl8ptl55ago227), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_f1cbljc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_f1cbljc F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sh1e27cf0k9if));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(5));
    gm_b0_1 t5 = gm_f_write_jog5i62_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpl8ptl55ago227), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_upr5k5n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_upr5k5n F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snc8fbp1a7m98));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(30));
    gm_b0_1 t5 = gm_f_write_vq1ifl4((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpls19nuda8st36), t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_upr5k5n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tnpifv20irnph a1) {
    struct gm_fr_write_upr5k5n F;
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
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_snc8fbp1a7m98));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(30));
    gm_b0_1 t5 = gm_f_write_vq1ifl4_sso7d0d((void *)NULL, cx, NULL, t2, t3, ((void *)&gm_tpls19nuda8st36), t4);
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
__attribute__((aligned(4))) void gm_f_emit_ai8524o(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_emit_ai8524o F;
    gm_b16_8 gm_l0; /* fr */
    gm_b16_8 gm_l1; /* n */
    gm_b16_8 gm_l2; /* fname */
    uint8_t gm_l3; /* target */
    uint8_t gm_l4; /* defers */
    uint64_t gm_l7; /* k */
    GM_STACK_CHECK(&F, 1581u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l10;
    gm_tecves66ek1ch gm_l11;
    gm_tecves66ek1ch gm_l12;
    void * t7 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l7));
    gm_b16_8 t10 = gm_f_frame_name_stddmgg((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l0 = t10;
    {
        void * t11 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        gm_b16_8 t12 = gm_l0;
        gm_b16_8 t13 = gm_l0;
        gm_t6j6smj7qoctu t14;
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 16), t13);
        gm_b0_1 t15 = gm_f_linef_n1p06ei((void *)NULL, cx, NULL, t11, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t16 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_ss3op0i298nem));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(68));
    gm_b0_1 t18 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    gm_b16_8 t20;
    GM_ST(void *, (uint8_t *)&t20, (void *)(gm_ss3kah49g222u));
    GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(32));
    gm_b0_1 t21 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t22 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    void * t23 = GM_LD(void *, ((uint8_t *)t22));
    uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 1144) + 1));
    if (t24) {
        {
            {
                void * t25 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
                void * t26 = GM_LD(void *, ((uint8_t *)t25));
                void * t27 = GM_LD(void *, ((uint8_t *)t26));
                void * t28 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
                uint32_t t29 = GM_LD(uint32_t, (((uint8_t *)t28) + 8));
                gm_f_backtrace_name_q6ftfue((void *)&gm_l10, (void *)NULL, cx, NULL, t27, t29);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (!t30) {
                    goto gm_lb2;
                }
                gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l1 = t31;
                gm_b16_8 t32 = gm_l1;
                gm_b16_8 t33 = gm_f_c_string_n7h27b3((void *)NULL, cx, NULL, t32);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l2 = t33;
                goto gm_lb1;
            }
gm_lb2:;
            gm_b16_8 t34;
            GM_ST(void *, (uint8_t *)&t34, (void *)(gm_s04qus0luoga5));
            GM_ST(uintptr_t, (uint8_t *)&t34 + 8, (uintptr_t)(4));
            gm_l2 = t34;
        }
gm_lb1:;
        void * t35 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        gm_b16_8 t36 = gm_l2;
        gm_tnpifv20irnph t37;
        GM_ST(gm_b16_8, ((uint8_t *)&t37 + 0), t36);
        gm_b0_1 t38 = gm_f_linef_reujofp((void *)NULL, cx, NULL, t35, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t39 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    void * t40 = (void *)(((uint8_t *)t39) + 128);
    gm_b16_8 t41;
    GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sv89ta651gq7u));
    GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(19));
    gm_b0_1 t42 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t40, t41);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t43 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l0));
        void * t44 = (void *)(((uint8_t *)t43) + 200);
        uint32_t t45 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l2));
        void * t46 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        uint64_t t47 = GM_LD(uint64_t, ((((uint8_t *)t46) + 184) + 8));
        void * t48 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l0));
        uint32_t t49 = GM_LD(uint32_t, (((uint8_t *)t48) + 280));
        gm_t1opl54lmn5nv t50;
        GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&t50 + 20, 0);
        GM_ST(uint32_t, ((uint8_t *)&t50 + 0), t45);
        GM_ST(uint64_t, ((uint8_t *)&t50 + 8), t47);
        GM_ST(uint32_t, ((uint8_t *)&t50 + 16), t49);
        gm_b0_1 t51 = gm_f_push_fndhuqn((void *)NULL, cx, NULL, t44, &t50);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l4));
    uint32_t t53 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l2));
    uint8_t t54 = gm_f_crosses_defer_f8sg8li(t52, t53);
    gm_l3 = t54;
    uint8_t t55 = gm_l3;
    if (t55) {
        void * t56 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        void * t57 = (void *)(((uint8_t *)t56) + 184);
        void * t58 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        uint32_t t59 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l2));
        uint32_t t60 = gm_f_exit_label_oik4dtq(t59);
        void * t61 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l0));
        void * t62 = GM_LD(void *, (((uint8_t *)t61) + 32));
        uint64_t t63 = GM_LD(uint64_t, ((((uint8_t *)t61) + 32) + 8));
        uint32_t t64 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l2));
        if ((uintptr_t)t64 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t64, t63, gm_srckqq23s76kk95, 226, 65);
        gm_b16_8 t65 = GM_LD(gm_b16_8, (((uint8_t *)t62) + (uintptr_t)t64 * 16));
        gm_tnvlimrgaoadd t66;
        gm_f_with_scope_o670qbc((void *)&t66, (void *)NULL, cx, NULL, t58, t60, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t67 = gm_f_push_pcqb56b((void *)NULL, cx, NULL, t57, &t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l4));
    uint8_t t69 = gm_f_has_defer_l23mi72(t68);
    gm_l4 = t69;
    uint8_t t70 = gm_l4;
    if (t70) {
        void * t71 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        void * t72 = (void *)(((uint8_t *)t71) + 184);
        void * t73 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        void * t74 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l1));
        gm_tnvlimrgaoadd t75;
        gm_f_block_scope_e3cgusu((void *)&t75, (void *)NULL, cx, NULL, t73, t74);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t76 = gm_f_push_pcqb56b((void *)NULL, cx, NULL, t72, &t75);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t77 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l0));
        gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l4));
        gm_f_lc_list_68nlptp((void *)&F.l5, (void *)NULL, cx, NULL, t77, t78);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t79 = gm_l4;
    if (t79) {
        {
            void * t80 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
            void * t81 = (void *)(((uint8_t *)t80) + 184);
            gm_f_pop_g2usrvd((void *)&gm_l11, t81);
        }
        uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l11))[120] != 0);
        if (!t82) gm_trap("unwrap of null", gm_srckqq23s76kk95, 231, 23);
        {
            memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l11), 120);
        }
        uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 56) + 8));
        gm_l7 = t83;
        {
            for (;;) {
                uint64_t t84 = gm_l7;
                uint8_t t85 = (t84 > ((uint64_t)0ULL));
                if (!t85) {
                    goto gm_lb3;
                }
                {
                    uint64_t t86 = gm_l7;
                    uint64_t x89 = t86;
                    uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                    if (o88) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 234, 17);
                    uint64_t t90 = r87;
                    gm_l7 = t90;
                    void * t91 = GM_LD(void *, (((uint8_t *)&F.l6) + 56));
                    uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)&F.l6) + 56) + 8));
                    uint64_t t93 = gm_l7;
                    if ((uintptr_t)t93 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t93, t92, gm_srckqq23s76kk95, 235, 22);
                    memmove(((uint8_t *)&F.l8), (((uint8_t *)t91) + (uintptr_t)t93 * 40), 40);
                    uint8_t t94 = GM_LD(uint8_t, ((uint8_t *)&F.l8));
                    uint8_t t95 = (uint8_t)!t94;
                    if (t95) {
                        void * t96 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
                        gm_th2lqbo77pvsc t97;
                        memset(&t97, 0, sizeof t97);
                        gm_b0_1 t98 = gm_f_defer_body_avm7tau((void *)NULL, cx, NULL, t96, &t97, &(*(gm_tmqm4tk26rmca *)((uint8_t *)&F.l8)), ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
gm_lb5:;
            }
        }
gm_lb3:;
        {
            void * t99 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
            gm_b0_1 t100 = gm_f_end_scope_45ar5qv((void *)NULL, cx, NULL, t99, &(*(gm_tnvlimrgaoadd *)((uint8_t *)&F.l6)), ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    uint8_t t101 = gm_l3;
    if (t101) {
        {
            void * t102 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
            void * t103 = (void *)(((uint8_t *)t102) + 184);
            gm_f_pop_g2usrvd((void *)&gm_l12, t103);
        }
        uint8_t t104 = (uint8_t)((((uint8_t *)&gm_l12))[120] != 0);
        if (!t104) gm_trap("unwrap of null", gm_srckqq23s76kk95, 241, 23);
        {
            memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l12), 120);
        }
        {
            void * t105 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
            gm_b0_1 t106 = gm_f_end_scope_45ar5qv((void *)NULL, cx, NULL, t105, &(*(gm_tnvlimrgaoadd *)((uint8_t *)&F.l9)), ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        void * t107 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l0));
        void * t108 = (void *)(((uint8_t *)t107) + 200);
        gm_tmjaknujsf0ds t109;
        gm_f_pop_rq39oth((void *)&t109, t108);
    }
    uint8_t t110 = (uint8_t)!((((uint8_t *)&F.l5))[0] != 0);
    if (t110) {
    } else {
        gm_t08olq97rscn3 t111 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l5) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t111);
        goto gm_fdone;
    }
    void * t112 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    void * t113 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l0));
    void * t114 = GM_LD(void *, (((uint8_t *)t113) + 32));
    uint64_t t115 = GM_LD(uint64_t, ((((uint8_t *)t113) + 32) + 8));
    uint32_t t116 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l2));
    if ((uintptr_t)t116 >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)t116, t115, gm_srckqq23s76kk95, 246, 18);
    gm_b16_8 t117 = GM_LD(gm_b16_8, (((uint8_t *)t114) + (uintptr_t)t116 * 16));
    gm_b0_1 t118 = gm_f_label_710oev4((void *)NULL, cx, NULL, t112, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t119 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    gm_b16_8 t120;
    GM_ST(void *, (uint8_t *)&t120, (void *)(gm_sjibpf3glbc54));
    GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(8));
    gm_b0_1 t121 = gm_f_label_710oev4((void *)NULL, cx, NULL, t119, t120);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t122 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    void * t123 = GM_LD(void *, ((uint8_t *)t122));
    uint8_t t124 = GM_LD(uint8_t, ((((uint8_t *)t123) + 1144) + 2));
    if (t124) {
        void * t125 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        gm_b16_8 t126;
        GM_ST(void *, (uint8_t *)&t126, (void *)(gm_smr5ddngcjuao));
        GM_ST(uintptr_t, (uint8_t *)&t126 + 8, (uintptr_t)(18));
        gm_b0_1 t127 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t125, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t128 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l0));
        void * t129 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l1));
        gm_b0_1 t130 = gm_f_lc_safe_unwound_qnvu03j((void *)NULL, cx, NULL, t128, t129, ((uint8_t)1));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t131 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
        gm_b16_8 t132;
        GM_ST(void *, (uint8_t *)&t132, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(1));
        gm_b0_1 t133 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t131, t132);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t134 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lc_outline_body_3tbhs8l *)((&F.h)->up))->l5));
    void * t135 = (void *)(((uint8_t *)t134) + 128);
    gm_b16_8 t136;
    GM_ST(void *, (uint8_t *)&t136, (void *)(gm_sbogjvj4tk89h));
    GM_ST(uintptr_t, (uint8_t *)&t136 + 8, (uintptr_t)(36));
    gm_b0_1 t137 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t135, t136);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_defer_l23mi72(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_defer_l23mi72 F;
    gm_b16_8 gm_l0; /* insts */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 119u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    gm_b16_8 t10 = gm_l0;
    gm_l1 = t10;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t11 = gm_l2;
            uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                void * t14 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t16 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t14) + (uintptr_t)t16 * 224), 224);
                        {
                            {
                                uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                uint8_t t18 = (uint8_t)(t17 == ((uint8_t)33ULL));
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                gm_l4 = ((uint8_t)1);
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                gm_l4 = ((uint8_t)0);
                                goto gm_lb6;
                            }
gm_lb8:;
                            gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 85, 12);
                        }
gm_lb6:;
                        uint8_t t19 = gm_l4;
                        if (t19) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 84, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t20 = gm_l2;
            uint64_t t21 = (uint64_t)((uint64_t)t20 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t21;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_br_6opqg08(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lc_br_6opqg08 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* l */
    void * gm_l2; /* fg */
    uint64_t gm_l3; /* i */
    gm_t1opl54lmn5nv gm_l4; /* o */
    uint8_t gm_l5; /* crossing */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* j */
    void * gm_l9; /* s */
    GM_STACK_CHECK(&F, 712u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l2 = t13;
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 200) + 8));
    gm_l3 = t15;
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint8_t t17 = (t16 > ((uint64_t)0ULL));
            if (!t17) {
                goto gm_lb1;
            }
            {
                uint64_t t18 = gm_l3;
                uint64_t x21 = t18;
                uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
                if (o20) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 95, 9);
                uint64_t t22 = r19;
                gm_l3 = t22;
                void * t23 = gm_l0;
                void * t24 = GM_LD(void *, (((uint8_t *)t23) + 200));
                uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 200) + 8));
                uint64_t t26 = gm_l3;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srckqq23s76kk95, 96, 14);
                memmove(((uint8_t *)&gm_l4), (((uint8_t *)t24) + (uintptr_t)t26 * 24), 24);
                uint32_t t27 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                uint32_t t28 = gm_l1;
                uint8_t t29 = (!(t27 == t28));
                if (t29) {
                    goto gm_lb3;
                }
                uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 16));
                void * t31 = gm_l0;
                uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t31) + 280));
                uint8_t t33 = (t30 < t32);
                if (t33) {
                    void * t34 = gm_l2;
                    gm_b16_8 t35;
                    GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sb8kl54a499bf));
                    GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(6));
                    uint32_t t36 = gm_l1;
                    gm_t9qkh0rsooc8d t37;
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)1ULL));
                    uint32_t t38 = gm_f_exit_label_oik4dtq(t36);
                    gm_t88rcucg1b7uk t39;
                    GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t38);
                    gm_b16_8 t40 = gm_f_format_32n178h((void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
                    gm_b16_8 t42;
                    GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(1));
                    gm_b0_1 t43 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t34, t37, t35, t41, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                gm_l5 = ((uint8_t)0);
                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l7 = t44;
                void * t45 = gm_l2;
                uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 184) + 8));
                gm_l6 = t46;
                {
                    for (;;) {
                        uint64_t t47 = gm_l7;
                        uint64_t t48 = gm_l6;
                        uint8_t t49 = (t47 < t48);
                        if (!t49) {
                            goto gm_lb4;
                        }
                        {
                            {
                                {
                                    uint64_t t50 = gm_l7;
                                    gm_l8 = t50;
                                    void * t51 = gm_l2;
                                    void * t52 = GM_LD(void *, (((uint8_t *)t51) + 184));
                                    uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 184) + 8));
                                    uint64_t t54 = gm_l8;
                                    if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srckqq23s76kk95, 105, 19);
                                    void * t55 = (void *)(((uint8_t *)t52) + (uintptr_t)t54 * 120);
                                    gm_l9 = t55;
                                    {
                                        {
                                            {
                                                void * t56 = gm_l9;
                                                gm_tbf8u1b86cgmi t57 = GM_LD(gm_tbf8u1b86cgmi, ((uint8_t *)t56));
                                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&t57) + 0));
                                                uint8_t t59 = (uint8_t)((t58 == ((uint8_t)0ULL)));
                                                if (!t59) {
                                                    goto gm_lb10;
                                                }
                                            }
                                            void * t60 = gm_l9;
                                            uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 56) + 8));
                                            uint8_t t62 = (t61 > ((uint64_t)0ULL));
                                            if (!t62) {
                                                goto gm_lb10;
                                            }
                                            gm_l5 = ((uint8_t)1);
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                    }
gm_lb9:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 104, 9);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t63 = gm_l7;
                        uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t64;
                    }
                }
gm_lb4:;
                uint8_t t65 = gm_l5;
                if (t65) {
                    void * t66 = gm_l2;
                    gm_b16_8 t67;
                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sb8kl54a499bf));
                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(6));
                    uint32_t t68 = gm_l1;
                    gm_t9qkh0rsooc8d t69;
                    GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)1ULL));
                    uint32_t t70 = gm_f_exit_label_oik4dtq(t68);
                    gm_t88rcucg1b7uk t71;
                    GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t70);
                    gm_b16_8 t72 = gm_f_format_32n178h((void *)NULL, cx, NULL, t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                    gm_b16_8 t74;
                    GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(1));
                    gm_b0_1 t75 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t66, t69, t67, t73, t74);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                uint64_t t76 = gm_l3;
                void * t77 = gm_l0;
                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 352));
                uint8_t t79 = (t76 < t78);
                if (t79) {
                    void * t80 = gm_l2;
                    void * t81 = gm_l0;
                    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 32));
                    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 32) + 8));
                    uint32_t t84 = gm_l1;
                    if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srckqq23s76kk95, 114, 21);
                    gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)t82) + (uintptr_t)t84 * 16));
                    gm_tf5srh4mp4b3i t86;
                    memset(&t86, 0, sizeof t86);
                    gm_b0_1 t87 = gm_f_jump_pvnkvme((void *)NULL, cx, NULL, t80, t85, t86);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                goto gm_lb1;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t88 = gm_l2;
    void * t89 = gm_l0;
    void * t90 = GM_LD(void *, (((uint8_t *)t89) + 32));
    uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 32) + 8));
    uint32_t t92 = gm_l1;
    if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srckqq23s76kk95, 119, 26);
    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t90) + (uintptr_t)t92 * 16));
    gm_tnpifv20irnph t94;
    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t93);
    gm_b0_1 t95 = gm_f_linef_njoe3l6((void *)NULL, cx, NULL, t88, t94);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_br_6opqg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lc_br_6opqg08 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* l */
    void * gm_l2; /* fg */
    uint64_t gm_l3; /* i */
    gm_t1opl54lmn5nv gm_l4; /* o */
    uint8_t gm_l5; /* crossing */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* j */
    void * gm_l9; /* s */
    GM_STACK_CHECK(&F, 712u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    gm_l2 = t13;
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 200) + 8));
    gm_l3 = t15;
    {
        for (;;) {
            uint64_t t16 = gm_l3;
            uint8_t t17 = (t16 > ((uint64_t)0ULL));
            if (!t17) {
                goto gm_lb1;
            }
            {
                uint64_t t18 = gm_l3;
                uint64_t x21 = t18;
                uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
                if (o20) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 95, 9);
                uint64_t t22 = r19;
                gm_l3 = t22;
                void * t23 = gm_l0;
                void * t24 = GM_LD(void *, (((uint8_t *)t23) + 200));
                uint64_t t25 = GM_LD(uint64_t, ((((uint8_t *)t23) + 200) + 8));
                uint64_t t26 = gm_l3;
                if ((uintptr_t)t26 >= (uintptr_t)(t25)) gm_trap_index((uintptr_t)t26, t25, gm_srckqq23s76kk95, 96, 14);
                memmove(((uint8_t *)&gm_l4), (((uint8_t *)t24) + (uintptr_t)t26 * 24), 24);
                uint32_t t27 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
                uint32_t t28 = gm_l1;
                uint8_t t29 = (!(t27 == t28));
                if (t29) {
                    goto gm_lb3;
                }
                uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 16));
                void * t31 = gm_l0;
                uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t31) + 280));
                uint8_t t33 = (t30 < t32);
                if (t33) {
                    void * t34 = gm_l2;
                    gm_b16_8 t35;
                    GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sb8kl54a499bf));
                    GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(6));
                    uint32_t t36 = gm_l1;
                    gm_t9qkh0rsooc8d t37;
                    GM_ST(uint8_t, ((uint8_t *)&t37 + 0), ((uint8_t)1ULL));
                    uint32_t t38 = gm_f_exit_label_oik4dtq(t36);
                    gm_t88rcucg1b7uk t39;
                    GM_ST(uint32_t, ((uint8_t *)&t39 + 0), t38);
                    gm_b16_8 t40 = gm_f_format_32n178h_sso7d0d((void *)NULL, cx, NULL, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
                    gm_b16_8 t42;
                    GM_ST(void *, (uint8_t *)&t42, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(1));
                    gm_b0_1 t43 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t34, t37, t35, t41, t42);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                gm_l5 = ((uint8_t)0);
                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                gm_l7 = t44;
                void * t45 = gm_l2;
                uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 184) + 8));
                gm_l6 = t46;
                {
                    for (;;) {
                        uint64_t t47 = gm_l7;
                        uint64_t t48 = gm_l6;
                        uint8_t t49 = (t47 < t48);
                        if (!t49) {
                            goto gm_lb4;
                        }
                        {
                            {
                                {
                                    uint64_t t50 = gm_l7;
                                    gm_l8 = t50;
                                    void * t51 = gm_l2;
                                    void * t52 = GM_LD(void *, (((uint8_t *)t51) + 184));
                                    uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t51) + 184) + 8));
                                    uint64_t t54 = gm_l8;
                                    if ((uintptr_t)t54 >= (uintptr_t)(t53)) gm_trap_index((uintptr_t)t54, t53, gm_srckqq23s76kk95, 105, 19);
                                    void * t55 = (void *)(((uint8_t *)t52) + (uintptr_t)t54 * 120);
                                    gm_l9 = t55;
                                    {
                                        {
                                            {
                                                void * t56 = gm_l9;
                                                gm_tbf8u1b86cgmi t57 = GM_LD(gm_tbf8u1b86cgmi, ((uint8_t *)t56));
                                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&t57) + 0));
                                                uint8_t t59 = (uint8_t)((t58 == ((uint8_t)0ULL)));
                                                if (!t59) {
                                                    goto gm_lb10;
                                                }
                                            }
                                            void * t60 = gm_l9;
                                            uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 56) + 8));
                                            uint8_t t62 = (t61 > ((uint64_t)0ULL));
                                            if (!t62) {
                                                goto gm_lb10;
                                            }
                                            gm_l5 = ((uint8_t)1);
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                    }
gm_lb9:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 104, 9);
                            }
gm_lb7:;
                        }
gm_lb6:;
                        uint64_t t63 = gm_l7;
                        uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t64;
                    }
                }
gm_lb4:;
                uint8_t t65 = gm_l5;
                if (t65) {
                    void * t66 = gm_l2;
                    gm_b16_8 t67;
                    GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sb8kl54a499bf));
                    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(6));
                    uint32_t t68 = gm_l1;
                    gm_t9qkh0rsooc8d t69;
                    GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)1ULL));
                    uint32_t t70 = gm_f_exit_label_oik4dtq(t68);
                    gm_t88rcucg1b7uk t71;
                    GM_ST(uint32_t, ((uint8_t *)&t71 + 0), t70);
                    gm_b16_8 t72 = gm_f_format_32n178h_sso7d0d((void *)NULL, cx, NULL, t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                    gm_b16_8 t74;
                    GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(1));
                    gm_b0_1 t75 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t66, t69, t67, t73, t74);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                uint64_t t76 = gm_l3;
                void * t77 = gm_l0;
                uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 352));
                uint8_t t79 = (t76 < t78);
                if (t79) {
                    void * t80 = gm_l2;
                    void * t81 = gm_l0;
                    void * t82 = GM_LD(void *, (((uint8_t *)t81) + 32));
                    uint64_t t83 = GM_LD(uint64_t, ((((uint8_t *)t81) + 32) + 8));
                    uint32_t t84 = gm_l1;
                    if ((uintptr_t)t84 >= (uintptr_t)(t83)) gm_trap_index((uintptr_t)t84, t83, gm_srckqq23s76kk95, 114, 21);
                    gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)t82) + (uintptr_t)t84 * 16));
                    gm_tf5srh4mp4b3i t86;
                    memset(&t86, 0, sizeof t86);
                    gm_b0_1 t87 = gm_f_jump_pvnkvme_sso7d0d((void *)NULL, cx, NULL, t80, t85, t86);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = GM_ZERO(gm_b0_1);
                    goto gm_fret;
                }
                goto gm_lb1;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t88 = gm_l2;
    void * t89 = gm_l0;
    void * t90 = GM_LD(void *, (((uint8_t *)t89) + 32));
    uint64_t t91 = GM_LD(uint64_t, ((((uint8_t *)t89) + 32) + 8));
    uint32_t t92 = gm_l1;
    if ((uintptr_t)t92 >= (uintptr_t)(t91)) gm_trap_index((uintptr_t)t92, t91, gm_srckqq23s76kk95, 119, 26);
    gm_b16_8 t93 = GM_LD(gm_b16_8, (((uint8_t *)t90) + (uintptr_t)t92 * 16));
    gm_tnpifv20irnph t94;
    GM_ST(gm_b16_8, ((uint8_t *)&t94 + 0), t93);
    gm_b0_1 t95 = gm_f_linef_njoe3l6_sso7d0d((void *)NULL, cx, NULL, t88, t94);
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
inline __attribute__((aligned(4))) void gm_f_lc_defer_list_8u47fth(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_defer_list_8u47fth F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b0_1 t4 = gm_f_lc_relabel_kqlr74m((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t5 = gm_l0;
        gm_b16_8 t6 = gm_l1;
        gm_f_lc_list_68nlptp((void *)&gm_l2, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t7) {
    } else {
        gm_t08olq97rscn3 t8 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l2) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) void gm_f_lc_defer_list_8u47fth_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_defer_list_8u47fth F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l2;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_b0_1 t4 = gm_f_lc_relabel_kqlr74m_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t5 = gm_l0;
        gm_b16_8 t6 = gm_l1;
        gm_f_lc_list_68nlptp_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t7) {
    } else {
        gm_t08olq97rscn3 t8 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l2) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t8);
        goto gm_fdone;
    }
    {
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_exit_at7k0b8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t7pnmbsgd9mnq a1, const void * a2) {
    struct gm_fr_lc_exit_at7k0b8 F;
    void * gm_l0; /* c */
    gm_t7pnmbsgd9mnq gm_l1; /* kind */
    void * gm_l3; /* fg */
    gm_te9hrk0u35rev gm_l4; /* target */
    uint32_t gm_l5; /* levels */
    uint32_t gm_l6; /* lbl */
    gm_t88rcucg1b7uk gm_l8; /* vt */
    gm_b16_8 gm_l9; /* fr */
    gm_t88rcucg1b7uk gm_l11; /* vt */
    gm_te9hrk0u35rev gm_l12; /* target */
    uint32_t gm_l13; /* levels */
    uint32_t gm_l14; /* lbl */
    gm_b16_8 gm_l15; /* fr */
    uint32_t gm_l16; /* levels */
    gm_t88rcucg1b7uk gm_l17; /* ret */
    gm_b16_8 gm_l18; /* is_err */
    gm_t88rcucg1b7uk gm_l20; /* vt */
    gm_b16_8 gm_l21; /* xv */
    gm_b16_8 gm_l22; /* flag */
    gm_b16_8 gm_l23; /* fr */
    GM_STACK_CHECK(&F, 1703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l24;
    gm_tqgtd5gtgj65s gm_l25;
    gm_tommf4j9upomc gm_l26;
    gm_tqgtd5gtgj65s gm_l27;
    gm_tommf4j9upomc gm_l28;
    uint8_t gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_tommf4j9upomc gm_l31;
    {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, ((uint8_t *)t23));
        gm_l3 = t24;
        {
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
                    if (!t26) {
                        goto gm_lb2;
                    }
                    gm_te9hrk0u35rev t27 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l1) + 4));
                    gm_l4 = t27;
                    {
                        {
                            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                            if (!t29) {
                                goto gm_lb4;
                            }
                            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                            gm_l5 = t30;
                            uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)&gm_l4) + 4) + 4));
                            gm_l6 = t31;
                            {
                                {
                                    uint8_t t32 = (uint8_t)((((uint8_t *)a2))[48] != 0);
                                    if (!t32) {
                                        goto gm_lb6;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l7), ((uint8_t *)a2), 48);
                                    }
                                    void * t33 = gm_l3;
                                    uint32_t t34 = gm_l5;
                                    uint32_t t35 = gm_l6;
                                    uint8_t t36 = gm_f_is_with_label_rskslsd((void *)NULL, cx, NULL, t33, t34, t35);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    if (!t36) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t37 = gm_l0;
                                        void * t38 = GM_LD(void *, (((uint8_t *)t37) + 8));
                                        gm_t88rcucg1b7uk t39 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t38, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l7))));
                                        gm_l8 = t39;
                                    }
                                    void * t40 = gm_l3;
                                    void * t41 = GM_LD(void *, ((uint8_t *)t40));
                                    void * t42 = (void *)(((uint8_t *)t41) + 8);
                                    gm_t88rcucg1b7uk t43 = gm_l8;
                                    uint8_t t44 = gm_f_is_never_in5ftma(t42, GM_CONV(gm_csguankko4lmhd, t43));
                                    uint8_t t45 = (uint8_t)!t44;
                                    if (t45) {
                                        void * t46 = gm_l3;
                                        void * t47 = gm_l3;
                                        uint32_t t48 = gm_l5;
                                        uint32_t t49 = gm_l6;
                                        gm_t88rcucg1b7uk t50;
                                        GM_ST(uint32_t, ((uint8_t *)&t50 + 0), t49);
                                        gm_b16_8 t51 = gm_f_format_0dl6hna((void *)NULL, cx, NULL, t50);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                                        gm_b16_8 t53 = gm_f_frame_field_nj8m22n((void *)NULL, cx, NULL, t47, t48, t52);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t54 = gm_l0;
                                        gm_b16_8 t55 = gm_f_lc_val_vmqlov8((void *)NULL, cx, NULL, t54, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l7)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t6j6smj7qoctu t56;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t53);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
                                        gm_b0_1 t57 = gm_f_linef_uu8i6ue((void *)NULL, cx, NULL, t46, &t56);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb5;
                                }
gm_lb6:;
                            }
gm_lb5:;
                            {
                                void * t58 = gm_l3;
                                uint32_t t59 = gm_l5;
                                gm_f_frame_up_g8486eu((void *)&gm_l26, (void *)NULL, cx, NULL, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
                            gm_l9 = t60;
                            void * t61 = gm_l3;
                            gm_b16_8 t62 = gm_l9;
                            uint32_t t63 = gm_l6;
                            gm_t88rcucg1b7uk t64;
                            GM_ST(uint32_t, ((uint8_t *)&t64 + 0), t63);
                            gm_t9qkh0rsooc8d t65;
                            GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)1ULL));
                            gm_b16_8 t66 = gm_f_format_32n178h((void *)NULL, cx, NULL, t64);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                            gm_b16_8 t68;
                            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                            gm_b0_1 t69 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t61, t65, t62, t67, t68);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&gm_l25, 0, sizeof gm_l25);
                                ((uint8_t *)&gm_l25)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l25 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)1ULL));
                            if (!t71) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    uint8_t t72 = (uint8_t)((((uint8_t *)a2))[48] != 0);
                                    if (!t72) {
                                        goto gm_lb9;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), ((uint8_t *)a2), 48);
                                    }
                                    {
                                        void * t73 = gm_l0;
                                        void * t74 = GM_LD(void *, (((uint8_t *)t73) + 8));
                                        gm_t88rcucg1b7uk t75 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t74, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10))));
                                        gm_l11 = t75;
                                    }
                                    void * t76 = gm_l3;
                                    void * t77 = GM_LD(void *, ((uint8_t *)t76));
                                    void * t78 = (void *)(((uint8_t *)t77) + 8);
                                    gm_t88rcucg1b7uk t79 = gm_l11;
                                    uint8_t t80 = gm_f_is_void_vs2outo(t78, GM_CONV(gm_csguankko4lmhd, t79));
                                    uint8_t t81 = (uint8_t)!t80;
                                    if (t81) {
                                        void * t82 = gm_l3;
                                        gm_t88rcucg1b7uk t83 = gm_l11;
                                        gm_b16_8 t84;
                                        GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s7hi4f3a8v74u));
                                        GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(12));
                                        void * t85 = gm_l0;
                                        gm_b16_8 t86 = gm_f_lc_val_vmqlov8((void *)NULL, cx, NULL, t85, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t87 = gm_f_store_at7m90t((void *)NULL, cx, NULL, t82, t83, t84, t86);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                            }
gm_lb8:;
                            void * t88 = gm_l3;
                            gm_b16_8 t89;
                            GM_ST(void *, (uint8_t *)&t89, (void *)(gm_skf0mm42l0tsk));
                            GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(16));
                            gm_b16_8 t90;
                            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_s4s2nr1qc94po));
                            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(16));
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(1));
                            gm_t9qkh0rsooc8d t92;
                            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)1ULL));
                            gm_b0_1 t93 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t88, t92, t89, t90, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l25, 0, sizeof gm_l25);
                            ((uint8_t *)&gm_l25)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l25 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb3;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 37, 27);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l25), 40);
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)1ULL));
                    if (!t95) {
                        goto gm_lb10;
                    }
                    gm_te9hrk0u35rev t96 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l1) + 4));
                    gm_l12 = t96;
                    {
                        {
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)0ULL));
                            if (!t98) {
                                goto gm_lb12;
                            }
                            uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                            gm_l13 = t99;
                            uint32_t t100 = GM_LD(uint32_t, ((((uint8_t *)&gm_l12) + 4) + 4));
                            gm_l14 = t100;
                            {
                                void * t101 = gm_l3;
                                uint32_t t102 = gm_l13;
                                gm_f_frame_up_g8486eu((void *)&gm_l28, (void *)NULL, cx, NULL, t101, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l28));
                            gm_l15 = t103;
                            void * t104 = gm_l3;
                            gm_b16_8 t105 = gm_l15;
                            uint32_t t106 = gm_l14;
                            gm_t88rcucg1b7uk t107;
                            GM_ST(uint32_t, ((uint8_t *)&t107 + 0), t106);
                            gm_t9qkh0rsooc8d t108;
                            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)2ULL));
                            gm_b16_8 t109 = gm_f_format_32n178h((void *)NULL, cx, NULL, t107);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                            gm_b16_8 t111;
                            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(1));
                            gm_b0_1 t112 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t104, t108, t105, t110, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&gm_l27, 0, sizeof gm_l27);
                                ((uint8_t *)&gm_l27)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)1ULL));
                            if (!t114) {
                                goto gm_lb13;
                            }
                            void * t115 = gm_l3;
                            void * t116 = gm_l3;
                            gm_b16_8 t117 = gm_f_unit_8ekedsl((void *)NULL, cx, NULL, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t118;
                            GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t117);
                            gm_b0_1 t119 = gm_f_linef_q912sub((void *)NULL, cx, NULL, t115, t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t120 = gm_l3;
                            gm_b16_8 t121;
                            GM_ST(void *, (uint8_t *)&t121, (void *)(gm_sb8kl54a499bf));
                            GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(6));
                            gm_b16_8 t122;
                            GM_ST(void *, (uint8_t *)&t122, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(1));
                            gm_b16_8 t123;
                            GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(1));
                            gm_t9qkh0rsooc8d t124;
                            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)0ULL));
                            gm_b0_1 t125 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t120, t124, t121, t122, t123);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l27, 0, sizeof gm_l27);
                            ((uint8_t *)&gm_l27)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb11;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 54, 30);
                    }
gm_lb11:;
                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l27), 40);
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)2ULL));
                    if (!t127) {
                        goto gm_lb14;
                    }
                    uint32_t t128 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
                    gm_l16 = t128;
                    void * t129 = gm_l3;
                    uint32_t t130 = gm_l16;
                    gm_t88rcucg1b7uk t131 = gm_f_target_ret_q7qjs0g((void *)NULL, cx, NULL, t129, t130);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t131;
                    gm_b16_8 t132;
                    GM_ST(void *, (uint8_t *)&t132, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(1));
                    gm_l18 = t132;
                    {
                        {
                            uint8_t t133 = (uint8_t)((((uint8_t *)a2))[48] != 0);
                            if (!t133) {
                                goto gm_lb16;
                            }
                            {
                                memmove(((uint8_t *)&F.l19), ((uint8_t *)a2), 48);
                            }
                            {
                                void * t134 = gm_l0;
                                void * t135 = GM_LD(void *, (((uint8_t *)t134) + 8));
                                gm_t88rcucg1b7uk t136 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t135, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19))));
                                gm_l20 = t136;
                            }
                            {
                                void * t137 = gm_l0;
                                gm_b16_8 t138 = gm_f_lc_val_vmqlov8((void *)NULL, cx, NULL, t137, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l21 = t138;
                            }
                            {
                                {
                                    void * t139 = gm_l3;
                                    void * t140 = GM_LD(void *, ((uint8_t *)t139));
                                    void * t141 = (void *)(((uint8_t *)t140) + 8);
                                    gm_t88rcucg1b7uk t142 = gm_l17;
                                    gm_f_kind_ghvav22((void *)&gm_l30, t141, GM_CONV(gm_csguankko4lmhd, t142));
                                    {
                                        {
                                            uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                            uint8_t t144 = (uint8_t)(t143 == ((uint8_t)14ULL));
                                            if (!t144) {
                                                goto gm_lb20;
                                            }
                                            gm_l29 = ((uint8_t)1);
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        {
                                            gm_l29 = ((uint8_t)0);
                                            goto gm_lb19;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 71, 20);
                                    }
gm_lb19:;
                                    uint8_t t145 = gm_l29;
                                    if (!t145) {
                                        goto gm_lb18;
                                    }
                                    void * t146 = gm_l3;
                                    void * t147 = GM_LD(void *, ((uint8_t *)t146));
                                    void * t148 = (void *)(((uint8_t *)t147) + 8);
                                    gm_t88rcucg1b7uk t149 = gm_l20;
                                    uint8_t t150 = gm_f_is_never_in5ftma(t148, GM_CONV(gm_csguankko4lmhd, t149));
                                    uint8_t t151 = (uint8_t)!t150;
                                    if (!t151) {
                                        goto gm_lb18;
                                    }
                                    void * t152 = gm_l3;
                                    gm_t88rcucg1b7uk t153 = gm_l17;
                                    void * t154 = gm_l3;
                                    gm_t88rcucg1b7uk t155 = gm_l20;
                                    gm_b16_8 t156 = gm_l21;
                                    gm_b16_8 t157 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t154, t155, t156);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t158 = gm_f_res_is_err_11p8qlp((void *)NULL, cx, NULL, t152, t153, t157);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l18 = t158;
                                    goto gm_lb17;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            void * t159 = gm_l3;
                            void * t160 = gm_l3;
                            void * t161 = GM_LD(void *, ((uint8_t *)t160));
                            void * t162 = (void *)(((uint8_t *)t161) + 8);
                            gm_t88rcucg1b7uk t163 = gm_f_bool_ty_kotvo8t((void *)NULL, cx, NULL, t162);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t164 = gm_l18;
                            gm_b16_8 t165 = gm_f_tmp_uohsptq((void *)NULL, cx, NULL, t159, t163, t164);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l22 = t165;
                            void * t166 = gm_l3;
                            void * t167 = GM_LD(void *, ((uint8_t *)t166));
                            void * t168 = (void *)(((uint8_t *)t167) + 8);
                            gm_t88rcucg1b7uk t169 = gm_l20;
                            uint8_t t170 = gm_f_is_never_in5ftma(t168, GM_CONV(gm_csguankko4lmhd, t169));
                            uint8_t t171 = (uint8_t)!t170;
                            if (t171) {
                                void * t172 = gm_l3;
                                void * t173 = gm_l3;
                                uint32_t t174 = gm_l16;
                                gm_b16_8 t175;
                                GM_ST(void *, (uint8_t *)&t175, (void *)(gm_s1k3lfare8sei));
                                GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(3));
                                gm_b16_8 t176 = gm_f_frame_field_nj8m22n((void *)NULL, cx, NULL, t173, t174, t175);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t177 = gm_l21;
                                gm_t6j6smj7qoctu t178;
                                GM_ST(gm_b16_8, ((uint8_t *)&t178 + 0), t176);
                                GM_ST(gm_b16_8, ((uint8_t *)&t178 + 16), t177);
                                gm_b0_1 t179 = gm_f_linef_uu8i6ue((void *)NULL, cx, NULL, t172, &t178);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_b16_8 t180 = gm_l22;
                            gm_l18 = t180;
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    {
                        void * t181 = gm_l3;
                        uint32_t t182 = gm_l16;
                        gm_f_frame_up_g8486eu((void *)&gm_l31, (void *)NULL, cx, NULL, t181, t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                    gm_l23 = t183;
                    void * t184 = gm_l3;
                    gm_b16_8 t185 = gm_l23;
                    gm_b16_8 t186;
                    GM_ST(void *, (uint8_t *)&t186, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(1));
                    gm_b16_8 t187 = gm_l18;
                    gm_t9qkh0rsooc8d t188;
                    GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)0ULL));
                    gm_b0_1 t189 = gm_f_start_exit_m57dnn5((void *)NULL, cx, NULL, t184, t188, t185, t186, t187);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l24, 0, sizeof gm_l24);
                        ((uint8_t *)&gm_l24)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 36, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l24), 40);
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
__attribute__((aligned(4))) void gm_f_lc_exit_at7k0b8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t7pnmbsgd9mnq a1, const void * a2) {
    struct gm_fr_lc_exit_at7k0b8 F;
    void * gm_l0; /* c */
    gm_t7pnmbsgd9mnq gm_l1; /* kind */
    void * gm_l3; /* fg */
    gm_te9hrk0u35rev gm_l4; /* target */
    uint32_t gm_l5; /* levels */
    uint32_t gm_l6; /* lbl */
    gm_t88rcucg1b7uk gm_l8; /* vt */
    gm_b16_8 gm_l9; /* fr */
    gm_t88rcucg1b7uk gm_l11; /* vt */
    gm_te9hrk0u35rev gm_l12; /* target */
    uint32_t gm_l13; /* levels */
    uint32_t gm_l14; /* lbl */
    gm_b16_8 gm_l15; /* fr */
    uint32_t gm_l16; /* levels */
    gm_t88rcucg1b7uk gm_l17; /* ret */
    gm_b16_8 gm_l18; /* is_err */
    gm_t88rcucg1b7uk gm_l20; /* vt */
    gm_b16_8 gm_l21; /* xv */
    gm_b16_8 gm_l22; /* flag */
    gm_b16_8 gm_l23; /* fr */
    GM_STACK_CHECK(&F, 1703u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqgtd5gtgj65s gm_l24;
    gm_tqgtd5gtgj65s gm_l25;
    gm_tommf4j9upomc gm_l26;
    gm_tqgtd5gtgj65s gm_l27;
    gm_tommf4j9upomc gm_l28;
    uint8_t gm_l29;
    gm_tlehlk3mrhb8h gm_l30;
    gm_tommf4j9upomc gm_l31;
    {
        void * t23 = gm_l0;
        void * t24 = GM_LD(void *, ((uint8_t *)t23));
        gm_l3 = t24;
        {
            {
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)0ULL));
                    if (!t26) {
                        goto gm_lb2;
                    }
                    gm_te9hrk0u35rev t27 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l1) + 4));
                    gm_l4 = t27;
                    {
                        {
                            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                            if (!t29) {
                                goto gm_lb4;
                            }
                            uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)&gm_l4) + 4));
                            gm_l5 = t30;
                            uint32_t t31 = GM_LD(uint32_t, ((((uint8_t *)&gm_l4) + 4) + 4));
                            gm_l6 = t31;
                            {
                                {
                                    uint8_t t32 = (uint8_t)((((uint8_t *)a2))[48] != 0);
                                    if (!t32) {
                                        goto gm_lb6;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l7), ((uint8_t *)a2), 48);
                                    }
                                    void * t33 = gm_l3;
                                    uint32_t t34 = gm_l5;
                                    uint32_t t35 = gm_l6;
                                    uint8_t t36 = gm_f_is_with_label_rskslsd_sso7d0d((void *)NULL, cx, NULL, t33, t34, t35);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    if (!t36) {
                                        goto gm_lb6;
                                    }
                                    {
                                        void * t37 = gm_l0;
                                        void * t38 = GM_LD(void *, (((uint8_t *)t37) + 8));
                                        gm_t88rcucg1b7uk t39 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t38, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l7))));
                                        gm_l8 = t39;
                                    }
                                    void * t40 = gm_l3;
                                    void * t41 = GM_LD(void *, ((uint8_t *)t40));
                                    void * t42 = (void *)(((uint8_t *)t41) + 8);
                                    gm_t88rcucg1b7uk t43 = gm_l8;
                                    uint8_t t44 = gm_f_is_never_in5ftma(t42, GM_CONV(gm_csguankko4lmhd, t43));
                                    uint8_t t45 = (uint8_t)!t44;
                                    if (t45) {
                                        void * t46 = gm_l3;
                                        void * t47 = gm_l3;
                                        uint32_t t48 = gm_l5;
                                        uint32_t t49 = gm_l6;
                                        gm_t88rcucg1b7uk t50;
                                        GM_ST(uint32_t, ((uint8_t *)&t50 + 0), t49);
                                        gm_b16_8 t51 = gm_f_format_0dl6hna_sso7d0d((void *)NULL, cx, NULL, t50);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                                        gm_b16_8 t53 = gm_f_frame_field_nj8m22n_sso7d0d((void *)NULL, cx, NULL, t47, t48, t52);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t54 = gm_l0;
                                        gm_b16_8 t55 = gm_f_lc_val_vmqlov8_sso7d0d((void *)NULL, cx, NULL, t54, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l7)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t6j6smj7qoctu t56;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t53);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
                                        gm_b0_1 t57 = gm_f_linef_uu8i6ue_sso7d0d((void *)NULL, cx, NULL, t46, &t56);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb5;
                                }
gm_lb6:;
                            }
gm_lb5:;
                            {
                                void * t58 = gm_l3;
                                uint32_t t59 = gm_l5;
                                gm_f_frame_up_g8486eu_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t58, t59);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
                            gm_l9 = t60;
                            void * t61 = gm_l3;
                            gm_b16_8 t62 = gm_l9;
                            uint32_t t63 = gm_l6;
                            gm_t88rcucg1b7uk t64;
                            GM_ST(uint32_t, ((uint8_t *)&t64 + 0), t63);
                            gm_t9qkh0rsooc8d t65;
                            GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)1ULL));
                            gm_b16_8 t66 = gm_f_format_32n178h_sso7d0d((void *)NULL, cx, NULL, t64);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                            gm_b16_8 t68;
                            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(1));
                            gm_b0_1 t69 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t61, t65, t62, t67, t68);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&gm_l25, 0, sizeof gm_l25);
                                ((uint8_t *)&gm_l25)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l25 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)1ULL));
                            if (!t71) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    uint8_t t72 = (uint8_t)((((uint8_t *)a2))[48] != 0);
                                    if (!t72) {
                                        goto gm_lb9;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), ((uint8_t *)a2), 48);
                                    }
                                    {
                                        void * t73 = gm_l0;
                                        void * t74 = GM_LD(void *, (((uint8_t *)t73) + 8));
                                        gm_t88rcucg1b7uk t75 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t74, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10))));
                                        gm_l11 = t75;
                                    }
                                    void * t76 = gm_l3;
                                    void * t77 = GM_LD(void *, ((uint8_t *)t76));
                                    void * t78 = (void *)(((uint8_t *)t77) + 8);
                                    gm_t88rcucg1b7uk t79 = gm_l11;
                                    uint8_t t80 = gm_f_is_void_vs2outo(t78, GM_CONV(gm_csguankko4lmhd, t79));
                                    uint8_t t81 = (uint8_t)!t80;
                                    if (t81) {
                                        void * t82 = gm_l3;
                                        gm_t88rcucg1b7uk t83 = gm_l11;
                                        gm_b16_8 t84;
                                        GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s7hi4f3a8v74u));
                                        GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(12));
                                        void * t85 = gm_l0;
                                        gm_b16_8 t86 = gm_f_lc_val_vmqlov8_sso7d0d((void *)NULL, cx, NULL, t85, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t87 = gm_f_store_at7m90t_sso7d0d((void *)NULL, cx, NULL, t82, t83, t84, t86);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                            }
gm_lb8:;
                            void * t88 = gm_l3;
                            gm_b16_8 t89;
                            GM_ST(void *, (uint8_t *)&t89, (void *)(gm_skf0mm42l0tsk));
                            GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(16));
                            gm_b16_8 t90;
                            GM_ST(void *, (uint8_t *)&t90, (void *)(gm_s4s2nr1qc94po));
                            GM_ST(uintptr_t, (uint8_t *)&t90 + 8, (uintptr_t)(16));
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(1));
                            gm_t9qkh0rsooc8d t92;
                            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)1ULL));
                            gm_b0_1 t93 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t88, t92, t89, t90, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l25, 0, sizeof gm_l25);
                            ((uint8_t *)&gm_l25)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l25 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb3;
                        }
gm_lb7:;
                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 37, 27);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l25), 40);
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)1ULL));
                    if (!t95) {
                        goto gm_lb10;
                    }
                    gm_te9hrk0u35rev t96 = GM_LD(gm_te9hrk0u35rev, (((uint8_t *)&gm_l1) + 4));
                    gm_l12 = t96;
                    {
                        {
                            uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t98 = (uint8_t)(t97 == ((uint8_t)0ULL));
                            if (!t98) {
                                goto gm_lb12;
                            }
                            uint32_t t99 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                            gm_l13 = t99;
                            uint32_t t100 = GM_LD(uint32_t, ((((uint8_t *)&gm_l12) + 4) + 4));
                            gm_l14 = t100;
                            {
                                void * t101 = gm_l3;
                                uint32_t t102 = gm_l13;
                                gm_f_frame_up_g8486eu_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t101, t102);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_b16_8 t103 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l28));
                            gm_l15 = t103;
                            void * t104 = gm_l3;
                            gm_b16_8 t105 = gm_l15;
                            uint32_t t106 = gm_l14;
                            gm_t88rcucg1b7uk t107;
                            GM_ST(uint32_t, ((uint8_t *)&t107 + 0), t106);
                            gm_t9qkh0rsooc8d t108;
                            GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)2ULL));
                            gm_b16_8 t109 = gm_f_format_32n178h_sso7d0d((void *)NULL, cx, NULL, t107);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                            gm_b16_8 t111;
                            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(1));
                            gm_b0_1 t112 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t104, t108, t105, t110, t111);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                memset(&gm_l27, 0, sizeof gm_l27);
                                ((uint8_t *)&gm_l27)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb11;
                        }
gm_lb12:;
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)1ULL));
                            if (!t114) {
                                goto gm_lb13;
                            }
                            void * t115 = gm_l3;
                            void * t116 = gm_l3;
                            gm_b16_8 t117 = gm_f_unit_8ekedsl_sso7d0d((void *)NULL, cx, NULL, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t118;
                            GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t117);
                            gm_b0_1 t119 = gm_f_linef_q912sub_sso7d0d((void *)NULL, cx, NULL, t115, t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t120 = gm_l3;
                            gm_b16_8 t121;
                            GM_ST(void *, (uint8_t *)&t121, (void *)(gm_sb8kl54a499bf));
                            GM_ST(uintptr_t, (uint8_t *)&t121 + 8, (uintptr_t)(6));
                            gm_b16_8 t122;
                            GM_ST(void *, (uint8_t *)&t122, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(1));
                            gm_b16_8 t123;
                            GM_ST(void *, (uint8_t *)&t123, (void *)(gm_sicgmpca63jln));
                            GM_ST(uintptr_t, (uint8_t *)&t123 + 8, (uintptr_t)(1));
                            gm_t9qkh0rsooc8d t124;
                            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)0ULL));
                            gm_b0_1 t125 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t120, t124, t121, t122, t123);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            memset(&gm_l27, 0, sizeof gm_l27);
                            ((uint8_t *)&gm_l27)[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l27 + 8), GM_ZERO(gm_b0_1));
                            goto gm_lb11;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 54, 30);
                    }
gm_lb11:;
                    memmove(((uint8_t *)&gm_l24), ((uint8_t *)&gm_l27), 40);
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)2ULL));
                    if (!t127) {
                        goto gm_lb14;
                    }
                    uint32_t t128 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
                    gm_l16 = t128;
                    void * t129 = gm_l3;
                    uint32_t t130 = gm_l16;
                    gm_t88rcucg1b7uk t131 = gm_f_target_ret_q7qjs0g_sso7d0d((void *)NULL, cx, NULL, t129, t130);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l17 = t131;
                    gm_b16_8 t132;
                    GM_ST(void *, (uint8_t *)&t132, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t132 + 8, (uintptr_t)(1));
                    gm_l18 = t132;
                    {
                        {
                            uint8_t t133 = (uint8_t)((((uint8_t *)a2))[48] != 0);
                            if (!t133) {
                                goto gm_lb16;
                            }
                            {
                                memmove(((uint8_t *)&F.l19), ((uint8_t *)a2), 48);
                            }
                            {
                                void * t134 = gm_l0;
                                void * t135 = GM_LD(void *, (((uint8_t *)t134) + 8));
                                gm_t88rcucg1b7uk t136 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t135, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19))));
                                gm_l20 = t136;
                            }
                            {
                                void * t137 = gm_l0;
                                gm_b16_8 t138 = gm_f_lc_val_vmqlov8_sso7d0d((void *)NULL, cx, NULL, t137, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l19)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l21 = t138;
                            }
                            {
                                {
                                    void * t139 = gm_l3;
                                    void * t140 = GM_LD(void *, ((uint8_t *)t139));
                                    void * t141 = (void *)(((uint8_t *)t140) + 8);
                                    gm_t88rcucg1b7uk t142 = gm_l17;
                                    gm_f_kind_ghvav22((void *)&gm_l30, t141, GM_CONV(gm_csguankko4lmhd, t142));
                                    {
                                        {
                                            uint8_t t143 = GM_LD(uint8_t, (((uint8_t *)&gm_l30) + 0));
                                            uint8_t t144 = (uint8_t)(t143 == ((uint8_t)14ULL));
                                            if (!t144) {
                                                goto gm_lb20;
                                            }
                                            gm_l29 = ((uint8_t)1);
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                        {
                                            gm_l29 = ((uint8_t)0);
                                            goto gm_lb19;
                                        }
gm_lb21:;
                                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 71, 20);
                                    }
gm_lb19:;
                                    uint8_t t145 = gm_l29;
                                    if (!t145) {
                                        goto gm_lb18;
                                    }
                                    void * t146 = gm_l3;
                                    void * t147 = GM_LD(void *, ((uint8_t *)t146));
                                    void * t148 = (void *)(((uint8_t *)t147) + 8);
                                    gm_t88rcucg1b7uk t149 = gm_l20;
                                    uint8_t t150 = gm_f_is_never_in5ftma(t148, GM_CONV(gm_csguankko4lmhd, t149));
                                    uint8_t t151 = (uint8_t)!t150;
                                    if (!t151) {
                                        goto gm_lb18;
                                    }
                                    void * t152 = gm_l3;
                                    gm_t88rcucg1b7uk t153 = gm_l17;
                                    void * t154 = gm_l3;
                                    gm_t88rcucg1b7uk t155 = gm_l20;
                                    gm_b16_8 t156 = gm_l21;
                                    gm_b16_8 t157 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t154, t155, t156);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t158 = gm_f_res_is_err_11p8qlp_sso7d0d((void *)NULL, cx, NULL, t152, t153, t157);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l18 = t158;
                                    goto gm_lb17;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            void * t159 = gm_l3;
                            void * t160 = gm_l3;
                            void * t161 = GM_LD(void *, ((uint8_t *)t160));
                            void * t162 = (void *)(((uint8_t *)t161) + 8);
                            gm_t88rcucg1b7uk t163 = gm_f_bool_ty_kotvo8t_sso7d0d((void *)NULL, cx, NULL, t162);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t164 = gm_l18;
                            gm_b16_8 t165 = gm_f_tmp_uohsptq_sso7d0d((void *)NULL, cx, NULL, t159, t163, t164);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l22 = t165;
                            void * t166 = gm_l3;
                            void * t167 = GM_LD(void *, ((uint8_t *)t166));
                            void * t168 = (void *)(((uint8_t *)t167) + 8);
                            gm_t88rcucg1b7uk t169 = gm_l20;
                            uint8_t t170 = gm_f_is_never_in5ftma(t168, GM_CONV(gm_csguankko4lmhd, t169));
                            uint8_t t171 = (uint8_t)!t170;
                            if (t171) {
                                void * t172 = gm_l3;
                                void * t173 = gm_l3;
                                uint32_t t174 = gm_l16;
                                gm_b16_8 t175;
                                GM_ST(void *, (uint8_t *)&t175, (void *)(gm_s1k3lfare8sei));
                                GM_ST(uintptr_t, (uint8_t *)&t175 + 8, (uintptr_t)(3));
                                gm_b16_8 t176 = gm_f_frame_field_nj8m22n_sso7d0d((void *)NULL, cx, NULL, t173, t174, t175);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t177 = gm_l21;
                                gm_t6j6smj7qoctu t178;
                                GM_ST(gm_b16_8, ((uint8_t *)&t178 + 0), t176);
                                GM_ST(gm_b16_8, ((uint8_t *)&t178 + 16), t177);
                                gm_b0_1 t179 = gm_f_linef_uu8i6ue_sso7d0d((void *)NULL, cx, NULL, t172, &t178);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            gm_b16_8 t180 = gm_l22;
                            gm_l18 = t180;
                            goto gm_lb15;
                        }
gm_lb16:;
                    }
gm_lb15:;
                    {
                        void * t181 = gm_l3;
                        uint32_t t182 = gm_l16;
                        gm_f_frame_up_g8486eu_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t181, t182);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                    gm_l23 = t183;
                    void * t184 = gm_l3;
                    gm_b16_8 t185 = gm_l23;
                    gm_b16_8 t186;
                    GM_ST(void *, (uint8_t *)&t186, (void *)(gm_sicgmpca63jln));
                    GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(1));
                    gm_b16_8 t187 = gm_l18;
                    gm_t9qkh0rsooc8d t188;
                    GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)0ULL));
                    gm_b0_1 t189 = gm_f_start_exit_m57dnn5_sso7d0d((void *)NULL, cx, NULL, t184, t188, t185, t186, t187);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        memset(&gm_l24, 0, sizeof gm_l24);
                        ((uint8_t *)&gm_l24)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l24 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 36, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l24), 40);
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
__attribute__((aligned(4))) void gm_f_lc_outline_body_3tbhs8l(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4) {
    struct gm_fr_lc_outline_body_3tbhs8l F;
    uint32_t gm_l3; /* tl */
    gm_b16_8 gm_l6; /* name */
    uint8_t gm_l8; /* saved */
    gm_b16_8 gm_l9; /* saved_label */
    gm_closure gm_l10; /* emit */
    gm_b16_8 gm_l12; /* t */
    GM_STACK_CHECK(&F, 784u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    F.l5 = t3;
    {
        void * t4 = F.l5;
        gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 16));
        uint32_t t6 = gm_l3;
        void * t7 = F.l5;
        uint32_t t8 = gm_f_fresh_5kokjmg(t7);
        gm_t5hdnnftkup6m t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(uint32_t, ((uint8_t *)&t9 + 16), t6);
        GM_ST(uint32_t, ((uint8_t *)&t9 + 20), t8);
        gm_b16_8 t10 = gm_f_format_8p7u8pf((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t10;
    }
    void * t11 = F.l5;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)t11) + 8));
    F.l7 = t12;
    void * t13 = F.l5;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 242));
    gm_l8 = t14;
    void * t15 = F.l5;
    GM_ST(uint8_t, (((uint8_t *)t15) + 242), ((uint8_t)1));
    void * t16 = F.l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 32));
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 32) + 8));
    uint32_t t19 = F.l2;
    if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srckqq23s76kk95, 208, 20);
    gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t17) + (uintptr_t)t19 * 16));
    gm_l9 = t20;
    void * t21 = F.l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 32));
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 32) + 8));
    uint32_t t24 = F.l2;
    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srckqq23s76kk95, 209, 5);
    void * t25 = F.l5;
    uint32_t t26 = gm_f_fresh_5kokjmg(t25);
    gm_t88rcucg1b7uk t27;
    GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t26);
    gm_b16_8 t28 = gm_f_format_ghr8adg((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    GM_ST(gm_b16_8, (((uint8_t *)t22) + (uintptr_t)t24 * 16), t29);
    void * t30 = F.l0;
    void * t31 = F.l0;
    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t31) + 280));
    uint32_t r33; bool o34 = __builtin_add_overflow(t32, ((uint32_t)1ULL), &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srckqq23s76kk95, 210, 5);
    uint32_t t35 = r33;
    GM_ST(uint32_t, (((uint8_t *)t30) + 280), t35);
    void * t36 = F.l0;
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t36) + 360), t37);
    gm_closure t38 = ((gm_closure){(void *)gm_f_emit_ai8524o, (void *)&F.h, cx});
    gm_l10 = t38;
    {
        void * t39 = F.l5;
        gm_b16_8 t40 = gm_l6;
        gm_tnpifv20irnph t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
        gm_b16_8 t42 = gm_f_format_vfrm49j((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
        gm_b16_8 t44;
        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s10iv34fu7qe7));
        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(2));
        gm_closure t45 = gm_l10;
        gm_f_detached_nd71egs((void *)&F.l11, (void *)NULL, cx, NULL, t39, t43, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t46 = F.l0;
    void * t47 = F.l0;
    uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)t47) + 280));
    uint32_t x51 = t48;
    uint32_t r49 = (uint32_t)(x51 - ((uint32_t)1ULL)); bool o50 = r49 > x51;
    if (o50) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 258, 5);
    uint32_t t52 = r49;
    GM_ST(uint32_t, (((uint8_t *)t46) + 280), t52);
    void * t53 = F.l0;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t53) + 360), t54);
    void * t55 = F.l0;
    void * t56 = GM_LD(void *, (((uint8_t *)t55) + 32));
    uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 32) + 8));
    uint32_t t58 = F.l2;
    if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srckqq23s76kk95, 260, 5);
    gm_b16_8 t59 = gm_l9;
    GM_ST(gm_b16_8, (((uint8_t *)t56) + (uintptr_t)t58 * 16), t59);
    void * t60 = F.l5;
    uint8_t t61 = gm_l8;
    GM_ST(uint8_t, (((uint8_t *)t60) + 242), t61);
    uint8_t t62 = (uint8_t)!((((uint8_t *)&F.l11))[0] != 0);
    if (t62) {
    } else {
        gm_t08olq97rscn3 t63 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l11) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t63);
        goto gm_fdone;
    }
    gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 8));
    gm_l12 = t64;
    void * t65 = F.l5;
    void * t66 = GM_LD(void *, ((uint8_t *)t65));
    void * t67 = (void *)(((uint8_t *)t66) + 1952);
    gm_b16_8 t68 = gm_l6;
    gm_tnpifv20irnph t69;
    GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
    gm_b0_1 t70 = gm_f_write_upr5k5n((void *)NULL, cx, NULL, t67, t69);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t71 = F.l5;
    void * t72 = GM_LD(void *, ((uint8_t *)t71));
    void * t73 = (void *)(((uint8_t *)t72) + 1992);
    gm_b16_8 t74 = gm_l12;
    gm_b0_1 t75 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t76 = gm_l6;
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t77);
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
__attribute__((aligned(4))) void gm_f_lc_outline_body_3tbhs8l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4) {
    struct gm_fr_lc_outline_body_3tbhs8l F;
    uint32_t gm_l3; /* tl */
    gm_b16_8 gm_l6; /* name */
    uint8_t gm_l8; /* saved */
    gm_b16_8 gm_l9; /* saved_label */
    gm_closure gm_l10; /* emit */
    gm_b16_8 gm_l12; /* t */
    GM_STACK_CHECK(&F, 784u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    gm_l3 = a3;
    F.l4 = a4;
    void * t2 = F.l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    F.l5 = t3;
    {
        void * t4 = F.l5;
        gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 16));
        uint32_t t6 = gm_l3;
        void * t7 = F.l5;
        uint32_t t8 = gm_f_fresh_5kokjmg(t7);
        gm_t5hdnnftkup6m t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t5);
        GM_ST(uint32_t, ((uint8_t *)&t9 + 16), t6);
        GM_ST(uint32_t, ((uint8_t *)&t9 + 20), t8);
        gm_b16_8 t10 = gm_f_format_8p7u8pf_sso7d0d((void *)NULL, cx, NULL, &t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t10;
    }
    void * t11 = F.l5;
    uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)t11) + 8));
    F.l7 = t12;
    void * t13 = F.l5;
    uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t13) + 242));
    gm_l8 = t14;
    void * t15 = F.l5;
    GM_ST(uint8_t, (((uint8_t *)t15) + 242), ((uint8_t)1));
    void * t16 = F.l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 32));
    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 32) + 8));
    uint32_t t19 = F.l2;
    if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srckqq23s76kk95, 208, 20);
    gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t17) + (uintptr_t)t19 * 16));
    gm_l9 = t20;
    void * t21 = F.l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 32));
    uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 32) + 8));
    uint32_t t24 = F.l2;
    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srckqq23s76kk95, 209, 5);
    void * t25 = F.l5;
    uint32_t t26 = gm_f_fresh_5kokjmg(t25);
    gm_t88rcucg1b7uk t27;
    GM_ST(uint32_t, ((uint8_t *)&t27 + 0), t26);
    gm_b16_8 t28 = gm_f_format_ghr8adg_sso7d0d((void *)NULL, cx, NULL, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&t28));
    GM_ST(gm_b16_8, (((uint8_t *)t22) + (uintptr_t)t24 * 16), t29);
    void * t30 = F.l0;
    void * t31 = F.l0;
    uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t31) + 280));
    uint32_t r33; bool o34 = __builtin_add_overflow(t32, ((uint32_t)1ULL), &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srckqq23s76kk95, 210, 5);
    uint32_t t35 = r33;
    GM_ST(uint32_t, (((uint8_t *)t30) + 280), t35);
    void * t36 = F.l0;
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t36) + 360), t37);
    gm_closure t38 = ((gm_closure){(void *)gm_f_emit_ai8524o, (void *)&F.h, cx});
    gm_l10 = t38;
    {
        void * t39 = F.l5;
        gm_b16_8 t40 = gm_l6;
        gm_tnpifv20irnph t41;
        GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t40);
        gm_b16_8 t42 = gm_f_format_vfrm49j_sso7d0d((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
        gm_b16_8 t44;
        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_s10iv34fu7qe7));
        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(2));
        gm_closure t45 = gm_l10;
        gm_f_detached_nd71egs_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, t39, t43, t44, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t46 = F.l0;
    void * t47 = F.l0;
    uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)t47) + 280));
    uint32_t x51 = t48;
    uint32_t r49 = (uint32_t)(x51 - ((uint32_t)1ULL)); bool o50 = r49 > x51;
    if (o50) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 258, 5);
    uint32_t t52 = r49;
    GM_ST(uint32_t, (((uint8_t *)t46) + 280), t52);
    void * t53 = F.l0;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sr4qbrk6tlgaa));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(0));
    GM_ST(gm_b16_8, (((uint8_t *)t53) + 360), t54);
    void * t55 = F.l0;
    void * t56 = GM_LD(void *, (((uint8_t *)t55) + 32));
    uint64_t t57 = GM_LD(uint64_t, ((((uint8_t *)t55) + 32) + 8));
    uint32_t t58 = F.l2;
    if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srckqq23s76kk95, 260, 5);
    gm_b16_8 t59 = gm_l9;
    GM_ST(gm_b16_8, (((uint8_t *)t56) + (uintptr_t)t58 * 16), t59);
    void * t60 = F.l5;
    uint8_t t61 = gm_l8;
    GM_ST(uint8_t, (((uint8_t *)t60) + 242), t61);
    uint8_t t62 = (uint8_t)!((((uint8_t *)&F.l11))[0] != 0);
    if (t62) {
    } else {
        gm_t08olq97rscn3 t63 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l11) + 8));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 1;
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t63);
        goto gm_fdone;
    }
    gm_b16_8 t64 = GM_LD(gm_b16_8, (((uint8_t *)&F.l11) + 8));
    gm_l12 = t64;
    void * t65 = F.l5;
    void * t66 = GM_LD(void *, ((uint8_t *)t65));
    void * t67 = (void *)(((uint8_t *)t66) + 1952);
    gm_b16_8 t68 = gm_l6;
    gm_tnpifv20irnph t69;
    GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t68);
    gm_b0_1 t70 = gm_f_write_upr5k5n_sso7d0d((void *)NULL, cx, NULL, t67, t69);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t71 = F.l5;
    void * t72 = GM_LD(void *, ((uint8_t *)t71));
    void * t73 = (void *)(((uint8_t *)t72) + 1992);
    gm_b16_8 t74 = gm_l12;
    gm_b0_1 t75 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t73, t74);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t76 = gm_l6;
        gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 24, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 32, 0);
        ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t5o0tpv5jka2l *)gm_out) + 8), t77);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_relabel_kqlr74m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_relabel_kqlr74m F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* xs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l5; /* l */
    gm_b16_8 gm_l6; /* b */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* b */
    gm_b16_8 gm_l9; /* b */
    gm_b16_8 gm_l10; /* b */
    gm_b16_8 gm_l11; /* a */
    gm_b16_8 gm_l12; /* b */
    uint32_t gm_l13; /* l */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 821u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t19 = gm_l1;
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
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t23) + (uintptr_t)t25 * 224), 224);
                        {
                            {
                                {
                                    {
                                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t27 = (uint8_t)(t26 == ((uint8_t)27ULL));
                                        if (!t27) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                                        gm_l5 = t28;
                                        gm_b16_8 t29 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                        gm_l6 = t29;
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)28ULL));
                                        if (!t31) {
                                            goto gm_lb10;
                                        }
                                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                                        gm_l5 = t32;
                                        gm_b16_8 t33 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                        gm_l6 = t33;
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                void * t34 = gm_l0;
                                void * t35 = GM_LD(void *, (((uint8_t *)t34) + 32));
                                uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 32) + 8));
                                uint32_t t37 = gm_l5;
                                if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srckqq23s76kk95, 14, 17);
                                void * t38 = gm_l0;
                                void * t39 = GM_LD(void *, ((uint8_t *)t38));
                                uint32_t t40 = gm_f_fresh_5kokjmg(t39);
                                gm_t88rcucg1b7uk t41;
                                GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t40);
                                gm_b16_8 t42 = gm_f_format_ghr8adg((void *)NULL, cx, NULL, t41);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                                GM_ST(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 16), t43);
                                void * t44 = gm_l0;
                                gm_b16_8 t45 = gm_l6;
                                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                                gm_b0_1 t47 = gm_f_lc_relabel_kqlr74m((void *)NULL, cx, NULL, t44, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)36ULL));
                                        if (!t49) {
                                            goto gm_lb13;
                                        }
                                        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
                                        gm_l9 = t50;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t52 = (uint8_t)(t51 == ((uint8_t)33ULL));
                                        if (!t52) {
                                            goto gm_lb14;
                                        }
                                        gm_b16_8 t53 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                        gm_l9 = t53;
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t54 = gm_l0;
                                gm_b16_8 t55 = gm_l9;
                                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                gm_b0_1 t57 = gm_f_lc_relabel_kqlr74m((void *)NULL, cx, NULL, t54, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)29ULL));
                                if (!t59) {
                                    goto gm_lb15;
                                }
                                gm_b16_8 t60 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 48));
                                gm_l11 = t60;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 64));
                                gm_l12 = t61;
                                void * t62 = gm_l0;
                                gm_b16_8 t63 = gm_l11;
                                gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                                gm_b0_1 t65 = gm_f_lc_relabel_kqlr74m((void *)NULL, cx, NULL, t62, t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t66 = gm_l0;
                                gm_b16_8 t67 = gm_l12;
                                gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                                gm_b0_1 t69 = gm_f_lc_relabel_kqlr74m((void *)NULL, cx, NULL, t66, t68);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb15:;
                            {
                                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)37ULL));
                                if (!t71) {
                                    goto gm_lb16;
                                }
                                uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                                gm_l13 = t72;
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                gm_l14 = t73;
                                gm_b16_8 t74 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 96));
                                gm_l15 = t74;
                                void * t75 = gm_l0;
                                void * t76 = GM_LD(void *, (((uint8_t *)t75) + 32));
                                uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 32) + 8));
                                uint32_t t78 = gm_l13;
                                if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckqq23s76kk95, 23, 17);
                                void * t79 = gm_l0;
                                void * t80 = GM_LD(void *, ((uint8_t *)t79));
                                uint32_t t81 = gm_f_fresh_5kokjmg(t80);
                                gm_t88rcucg1b7uk t82;
                                GM_ST(uint32_t, ((uint8_t *)&t82 + 0), t81);
                                gm_b16_8 t83 = gm_f_format_ghr8adg((void *)NULL, cx, NULL, t82);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                                GM_ST(gm_b16_8, (((uint8_t *)t76) + (uintptr_t)t78 * 16), t84);
                                void * t85 = gm_l0;
                                gm_b16_8 t86 = gm_l14;
                                gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
                                gm_b0_1 t88 = gm_f_lc_relabel_kqlr74m((void *)NULL, cx, NULL, t85, t87);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t89 = gm_l0;
                                gm_b16_8 t90 = gm_l15;
                                gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                                gm_b0_1 t92 = gm_f_lc_relabel_kqlr74m((void *)NULL, cx, NULL, t89, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb16:;
                            {
                                goto gm_lb6;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 12, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 11, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t93 = gm_l3;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t94;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_relabel_kqlr74m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_relabel_kqlr74m F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* xs */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l5; /* l */
    gm_b16_8 gm_l6; /* b */
    uint32_t gm_l7; /* l */
    gm_b16_8 gm_l8; /* b */
    gm_b16_8 gm_l9; /* b */
    gm_b16_8 gm_l10; /* b */
    gm_b16_8 gm_l11; /* a */
    gm_b16_8 gm_l12; /* b */
    uint32_t gm_l13; /* l */
    gm_b16_8 gm_l14; /* a */
    gm_b16_8 gm_l15; /* b */
    GM_STACK_CHECK(&F, 821u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t19 = gm_l1;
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
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t23) + (uintptr_t)t25 * 224), 224);
                        {
                            {
                                {
                                    {
                                        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t27 = (uint8_t)(t26 == ((uint8_t)27ULL));
                                        if (!t27) {
                                            goto gm_lb9;
                                        }
                                        uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                                        gm_l5 = t28;
                                        gm_b16_8 t29 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                        gm_l6 = t29;
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)28ULL));
                                        if (!t31) {
                                            goto gm_lb10;
                                        }
                                        uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                                        gm_l5 = t32;
                                        gm_b16_8 t33 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                        gm_l6 = t33;
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    goto gm_lb7;
                                }
gm_lb8:;
                                void * t34 = gm_l0;
                                void * t35 = GM_LD(void *, (((uint8_t *)t34) + 32));
                                uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 32) + 8));
                                uint32_t t37 = gm_l5;
                                if ((uintptr_t)t37 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t37, t36, gm_srckqq23s76kk95, 14, 17);
                                void * t38 = gm_l0;
                                void * t39 = GM_LD(void *, ((uint8_t *)t38));
                                uint32_t t40 = gm_f_fresh_5kokjmg(t39);
                                gm_t88rcucg1b7uk t41;
                                GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t40);
                                gm_b16_8 t42 = gm_f_format_ghr8adg_sso7d0d((void *)NULL, cx, NULL, t41);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t43 = GM_LD(gm_b16_8, ((uint8_t *)&t42));
                                GM_ST(gm_b16_8, (((uint8_t *)t35) + (uintptr_t)t37 * 16), t43);
                                void * t44 = gm_l0;
                                gm_b16_8 t45 = gm_l6;
                                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&t45));
                                gm_b0_1 t47 = gm_f_lc_relabel_kqlr74m_sso7d0d((void *)NULL, cx, NULL, t44, t46);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                {
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)36ULL));
                                        if (!t49) {
                                            goto gm_lb13;
                                        }
                                        gm_b16_8 t50 = GM_LD(gm_b16_8, (((uint8_t *)&F.l4) + 16));
                                        gm_l9 = t50;
                                        goto gm_lb12;
                                    }
gm_lb13:;
                                    {
                                        uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                        uint8_t t52 = (uint8_t)(t51 == ((uint8_t)33ULL));
                                        if (!t52) {
                                            goto gm_lb14;
                                        }
                                        gm_b16_8 t53 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                        gm_l9 = t53;
                                        goto gm_lb12;
                                    }
gm_lb14:;
                                    goto gm_lb11;
                                }
gm_lb12:;
                                void * t54 = gm_l0;
                                gm_b16_8 t55 = gm_l9;
                                gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                gm_b0_1 t57 = gm_f_lc_relabel_kqlr74m_sso7d0d((void *)NULL, cx, NULL, t54, t56);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t59 = (uint8_t)(t58 == ((uint8_t)29ULL));
                                if (!t59) {
                                    goto gm_lb15;
                                }
                                gm_b16_8 t60 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 48));
                                gm_l11 = t60;
                                gm_b16_8 t61 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 64));
                                gm_l12 = t61;
                                void * t62 = gm_l0;
                                gm_b16_8 t63 = gm_l11;
                                gm_b16_8 t64 = GM_LD(gm_b16_8, ((uint8_t *)&t63));
                                gm_b0_1 t65 = gm_f_lc_relabel_kqlr74m_sso7d0d((void *)NULL, cx, NULL, t62, t64);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t66 = gm_l0;
                                gm_b16_8 t67 = gm_l12;
                                gm_b16_8 t68 = GM_LD(gm_b16_8, ((uint8_t *)&t67));
                                gm_b0_1 t69 = gm_f_lc_relabel_kqlr74m_sso7d0d((void *)NULL, cx, NULL, t66, t68);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb15:;
                            {
                                uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t71 = (uint8_t)(t70 == ((uint8_t)37ULL));
                                if (!t71) {
                                    goto gm_lb16;
                                }
                                uint32_t t72 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                                gm_l13 = t72;
                                gm_b16_8 t73 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 8));
                                gm_l14 = t73;
                                gm_b16_8 t74 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l4) + 16) + 96));
                                gm_l15 = t74;
                                void * t75 = gm_l0;
                                void * t76 = GM_LD(void *, (((uint8_t *)t75) + 32));
                                uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 32) + 8));
                                uint32_t t78 = gm_l13;
                                if ((uintptr_t)t78 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t78, t77, gm_srckqq23s76kk95, 23, 17);
                                void * t79 = gm_l0;
                                void * t80 = GM_LD(void *, ((uint8_t *)t79));
                                uint32_t t81 = gm_f_fresh_5kokjmg(t80);
                                gm_t88rcucg1b7uk t82;
                                GM_ST(uint32_t, ((uint8_t *)&t82 + 0), t81);
                                gm_b16_8 t83 = gm_f_format_ghr8adg_sso7d0d((void *)NULL, cx, NULL, t82);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
                                GM_ST(gm_b16_8, (((uint8_t *)t76) + (uintptr_t)t78 * 16), t84);
                                void * t85 = gm_l0;
                                gm_b16_8 t86 = gm_l14;
                                gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
                                gm_b0_1 t88 = gm_f_lc_relabel_kqlr74m_sso7d0d((void *)NULL, cx, NULL, t85, t87);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t89 = gm_l0;
                                gm_b16_8 t90 = gm_l15;
                                gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&t90));
                                gm_b0_1 t92 = gm_f_lc_relabel_kqlr74m_sso7d0d((void *)NULL, cx, NULL, t89, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb16:;
                            {
                                goto gm_lb6;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 12, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 11, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t93 = gm_l3;
            uint64_t t94 = (uint64_t)((uint64_t)t93 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t94;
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
__attribute__((aligned(4))) void gm_f_lc_with_on_42sauhk(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, const void * a5, gm_b16_8 a6) {
    struct gm_fr_lc_with_on_42sauhk F;
    void * gm_l0; /* c */
    void * gm_l1; /* i */
    uint32_t gm_l2; /* l */
    uint32_t gm_l3; /* tl */
    gm_b16_8 gm_l4; /* install */
    gm_b16_8 gm_l6; /* body */
    void * gm_l7; /* fg */
    gm_tl874t2atnlh3 gm_l8; /* span */
    gm_t9805qtonbsag gm_l9; /* result */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tp4rm55bg84ue gm_l12; /* x */
    gm_b16_8 gm_l13; /* st */
    gm_t88rcucg1b7uk gm_l14; /* sty */
    gm_b16_8 gm_l15; /* w */
    gm_b16_8 gm_l18; /* cx */
    gm_b16_8 gm_l19; /* loc */
    gm_b16_8 gm_l20; /* body_fn */
    gm_b16_8 gm_l21; /* fb */
    gm_b16_8 gm_l22; /* end */
    gm_b16_8 gm_l23; /* sp */
    gm_b16_8 gm_l24; /* sl */
    gm_b16_8 gm_l25; /* sa */
    uint32_t gm_l28; /* x */
    GM_STACK_CHECK(&F, 3838u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    memcpy(&F.l5, a5, sizeof F.l5);
    gm_l6 = a6;
    gm_t3sgnjno5kla9 gm_l30;
    gm_t5o0tpv5jka2l gm_l31;
    gm_tecves66ek1ch gm_l32;
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_l7 = t12;
        void * t13 = gm_l1;
        gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 208));
        gm_l8 = t14;
        gm_t9805qtonbsag t15;
        memset(&t15, 0, sizeof t15);
        gm_l9 = t15;
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 8));
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 72));
        gm_l10 = t18;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t19 = gm_l11;
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t21 = (t19 < t20);
                if (!t21) {
                    goto gm_lb1;
                }
                {
                    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t24 = gm_l11;
                    {
                        {
                            memmove(((uint8_t *)&gm_l12), (((uint8_t *)t22) + (uintptr_t)t24 * 20), 20);
                            uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                            uint32_t t26 = gm_l2;
                            uint8_t t27 = ((t25 == t26));
                            if (t27) {
                                gm_t9805qtonbsag t28 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l12) + 12));
                                gm_l9 = t28;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 129, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t29 = gm_l11;
                uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t30;
            }
        }
gm_lb1:;
        void * t31 = gm_l0;
        gm_b16_8 t32 = gm_f_lc_val_vmqlov8((void *)NULL, cx, NULL, t31, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t32;
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
        gm_t88rcucg1b7uk t35 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t34, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5))));
        gm_l14 = t35;
        void * t36 = gm_l7;
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sh40na9qbga3l));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
        gm_b0_1 t38 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t39 = gm_l7;
        void * t40 = gm_l7;
        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t40) + 168));
        uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)1ULL), &r42);
        if (o43) gm_trap("integer overflow in `+`", gm_srckqq23s76kk95, 135, 5);
        uint64_t t44 = r42;
        GM_ST(uint64_t, (((uint8_t *)t39) + 168), t44);
        void * t45 = gm_l7;
        uint32_t t46 = gm_f_fresh_5kokjmg(t45);
        gm_t88rcucg1b7uk t47;
        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t46);
        gm_b16_8 t48 = gm_f_format_2d30afk((void *)NULL, cx, NULL, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t48;
        void * t49 = gm_l7;
        gm_b16_8 t50 = gm_l15;
        gm_b16_8 t51 = gm_l15;
        gm_b16_8 t52 = gm_l15;
        gm_tfeab279c16rr t53;
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t50);
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t51);
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 32), t52);
        gm_b0_1 t54 = gm_f_linef_18bk901((void *)NULL, cx, NULL, t49, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t55 = gm_l0;
        void * t56 = (void *)(((uint8_t *)t55) + 240);
        uint32_t t57 = gm_l3;
        void * t58 = gm_l7;
        gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)t58) + 224));
        void * t60 = gm_l7;
        gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)t60) + 224));
        gm_b16_8 t62 = gm_l15;
        gm_tnpifv20irnph t63;
        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t62);
        gm_b16_8 t64 = gm_f_format_4k8ifi5((void *)NULL, cx, NULL, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
        gm_t9805qtonbsag t66;
        memset(&t66, 0, sizeof t66);
        gm_tso83rjb3trih t67;
        GM_ST(uint32_t, (uint8_t *)&t67 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t57);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 8), t59);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 24), t61);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 40), t65);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t67 + 56), t66);
        gm_b0_1 t68 = gm_f_push_cej17f5((void *)NULL, cx, NULL, t56, &t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t69 = gm_l0;
        gm_b16_8 t70 = gm_l4;
        gm_f_lc_list_68nlptp((void *)&F.l16, (void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t71 = gm_l0;
        void * t72 = (void *)(((uint8_t *)t71) + 240);
        gm_f_pop_se21tqr((void *)&gm_l30, t72);
        uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l30))[64] != 0);
        if (!t73) gm_trap("unwrap of null", gm_srckqq23s76kk95, 140, 12);
        memmove(((uint8_t *)&F.l17), ((uint8_t *)&gm_l30), 64);
        uint8_t t74 = (uint8_t)!((((uint8_t *)&F.l16))[0] != 0);
        if (t74) {
        } else {
            gm_t08olq97rscn3 t75 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l16) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t75);
            goto gm_fdone;
        }
        gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&F.l17) + 24));
        gm_l18 = t76;
        void * t77 = gm_l7;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        gm_tl874t2atnlh3 t79 = gm_l8;
        gm_b16_8 t80 = gm_f_src_loc_lrhtj7i((void *)NULL, cx, NULL, t78, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t80;
        void * t81 = gm_l0;
        void * t82 = gm_l1;
        uint32_t t83 = gm_l2;
        uint32_t t84 = gm_l3;
        gm_b16_8 t85 = gm_l6;
        gm_f_lc_outline_body_3tbhs8l((void *)&gm_l31, (void *)NULL, cx, NULL, t81, t82, t83, t84, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
        if (t86) {
        } else {
            gm_t08olq97rscn3 t87 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l31) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t87);
            goto gm_fdone;
        }
        gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l31) + 8));
        gm_l20 = t88;
        void * t89 = gm_l7;
        uint32_t t90 = gm_f_fresh_5kokjmg(t89);
        gm_t88rcucg1b7uk t91;
        GM_ST(uint32_t, ((uint8_t *)&t91 + 0), t90);
        gm_b16_8 t92 = gm_f_format_8ps3g8c((void *)NULL, cx, NULL, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t92;
        void * t93 = gm_l7;
        uint32_t t94 = gm_f_fresh_5kokjmg(t93);
        gm_t88rcucg1b7uk t95;
        GM_ST(uint32_t, ((uint8_t *)&t95 + 0), t94);
        gm_b16_8 t96 = gm_f_format_dn5pqnq((void *)NULL, cx, NULL, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t96;
        void * t97 = gm_l7;
        gm_b16_8 t98 = gm_l15;
        gm_b16_8 t99 = gm_l18;
        gm_t6j6smj7qoctu t100;
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t98);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t99);
        gm_b0_1 t101 = gm_f_linef_a6aj1e8((void *)NULL, cx, NULL, t97, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t102 = gm_l7;
        void * t103 = GM_LD(void *, ((uint8_t *)t102));
        uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t103) + 1144) + 2));
        if (t104) {
            void * t105 = gm_l7;
            gm_t88rcucg1b7uk t106 = gm_l14;
            gm_b16_8 t107 = gm_l13;
            gm_b16_8 t108 = gm_f_safe_slice_ptr_ts9m8if((void *)NULL, cx, NULL, t105, t106, t107);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t108;
            void * t109 = gm_l7;
            gm_t88rcucg1b7uk t110 = gm_l14;
            gm_b16_8 t111 = gm_l13;
            gm_b16_8 t112 = gm_f_safe_slice_len_tr8o01v((void *)NULL, cx, NULL, t109, t110, t111);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l24 = t112;
            void * t113 = gm_l7;
            gm_b16_8 t114 = gm_l21;
            gm_b16_8 t115 = gm_l15;
            gm_b16_8 t116 = gm_l23;
            gm_b16_8 t117 = gm_l24;
            gm_b16_8 t118 = gm_l20;
            gm_b16_8 t119 = gm_l19;
            gm_tif3elqk01bdl t120;
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t114);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t115);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 32), t116);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 48), t117);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 64), t118);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 80), t119);
            gm_b0_1 t121 = gm_f_linef_mr2s60r((void *)NULL, cx, NULL, t113, &t120);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t122 = gm_l7;
            gm_t88rcucg1b7uk t123 = gm_l14;
            gm_b16_8 t124 = gm_l13;
            gm_b16_8 t125 = gm_f_addr_of_hiaqkn0((void *)NULL, cx, NULL, t122, t123, t124);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l25 = t125;
            void * t126 = gm_l7;
            gm_b16_8 t127 = gm_l21;
            gm_b16_8 t128 = gm_l15;
            gm_b16_8 t129 = gm_l25;
            gm_b16_8 t130 = gm_f_slice_ptr_hojfgr5((void *)NULL, cx, NULL, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t131 = gm_l7;
            gm_b16_8 t132 = gm_l25;
            gm_b16_8 t133 = gm_f_slice_len_a3383br((void *)NULL, cx, NULL, t131, t132);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t134 = gm_l20;
            gm_b16_8 t135 = gm_l19;
            gm_tif3elqk01bdl t136;
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 0), t127);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 16), t128);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 32), t130);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 48), t133);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 64), t134);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 80), t135);
            gm_b0_1 t137 = gm_f_linef_bpj1eli((void *)NULL, cx, NULL, t126, &t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t138 = gm_l7;
        gm_b16_8 t139 = gm_l21;
        gm_b16_8 t140 = gm_l21;
        gm_b16_8 t141 = gm_l21;
        gm_b16_8 t142 = gm_l21;
        gm_b16_8 t143 = gm_l18;
        gm_tud7oovfvnf43 t144;
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t139);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 16), t140);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 32), t141);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 48), t142);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 64), t143);
        gm_b0_1 t145 = gm_f_linef_5dh0opk((void *)NULL, cx, NULL, t138, &t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t146 = gm_l7;
        gm_tl874t2atnlh3 t147 = gm_l8;
        gm_b0_1 t148 = gm_f_call_site_8n74to1((void *)NULL, cx, NULL, t146, t147);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t149 = gm_l7;
        gm_b16_8 t150 = gm_l15;
        gm_b16_8 t151 = gm_l21;
        gm_t6j6smj7qoctu t152;
        GM_ST(gm_b16_8, ((uint8_t *)&t152 + 0), t150);
        GM_ST(gm_b16_8, ((uint8_t *)&t152 + 16), t151);
        gm_b0_1 t153 = gm_f_linef_1rolpcl((void *)NULL, cx, NULL, t149, &t152);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t154 = gm_l7;
        gm_b16_8 t155;
        GM_ST(void *, (uint8_t *)&t155, (void *)(gm_si2pj4mpn1kn5));
        GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(10));
        gm_b0_1 t156 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t154, t155);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t157 = gm_l7;
        void * t158 = gm_l7;
        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)t158) + 168));
        uint64_t r160; bool o161 = __builtin_add_overflow(t159, ((uint64_t)1ULL), &r160);
        if (o161) gm_trap("integer overflow in `+`", gm_srckqq23s76kk95, 161, 5);
        uint64_t t162 = r160;
        GM_ST(uint64_t, (((uint8_t *)t157) + 168), t162);
    }
    {
        void * t163 = gm_l7;
        gm_b16_8 t164 = gm_l15;
        gm_tnpifv20irnph t165;
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
        gm_b0_1 t166 = gm_f_linef_sno81jj((void *)NULL, cx, NULL, t163, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t167 = gm_l7;
        gm_b16_8 t168 = gm_l15;
        gm_tnpifv20irnph t169;
        GM_ST(gm_b16_8, ((uint8_t *)&t169 + 0), t168);
        gm_b0_1 t170 = gm_f_linef_bi4h87v((void *)NULL, cx, NULL, t167, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t171 = gm_l7;
        gm_b16_8 t172 = gm_l15;
        gm_b16_8 t173 = gm_l15;
        gm_t6j6smj7qoctu t174;
        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 0), t172);
        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t173);
        gm_b0_1 t175 = gm_f_linef_3i1vegf((void *)NULL, cx, NULL, t171, &t174);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t176 = gm_l7;
        gm_b16_8 t177 = gm_l15;
        uint32_t t178 = gm_l3;
        gm_b16_8 t179 = gm_l19;
        gm_temv198mna2jp t180;
        GM_ST(uint32_t, (uint8_t *)&t180 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t180 + 0), t177);
        GM_ST(uint32_t, ((uint8_t *)&t180 + 16), t178);
        GM_ST(gm_b16_8, ((uint8_t *)&t180 + 24), t179);
        gm_b0_1 t181 = gm_f_linef_jr0k5jv((void *)NULL, cx, NULL, t176, &t180);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t182 = gm_l7;
        gm_b16_8 t183 = gm_l15;
        gm_b16_8 t184 = gm_l21;
        gm_t6j6smj7qoctu t185;
        GM_ST(gm_b16_8, ((uint8_t *)&t185 + 0), t183);
        GM_ST(gm_b16_8, ((uint8_t *)&t185 + 16), t184);
        gm_b0_1 t186 = gm_f_linef_8452eed((void *)NULL, cx, NULL, t182, &t185);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t187 = gm_l7;
        gm_b16_8 t188 = gm_l15;
        gm_b16_8 t189 = gm_l19;
        gm_t6j6smj7qoctu t190;
        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t188);
        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t189);
        gm_b0_1 t191 = gm_f_linef_b0sb1ch((void *)NULL, cx, NULL, t187, &t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t192 = gm_l7;
        void * t193 = gm_l0;
        void * t194 = GM_LD(void *, (((uint8_t *)t193) + 32));
        uint64_t t195 = GM_LD(uint64_t, ((((uint8_t *)t193) + 32) + 8));
        uint32_t t196 = gm_l2;
        if ((uintptr_t)t196 >= (uintptr_t)(t195)) gm_trap_index((uintptr_t)t196, t195, gm_srckqq23s76kk95, 169, 30);
        gm_b16_8 t197 = GM_LD(gm_b16_8, (((uint8_t *)t194) + (uintptr_t)t196 * 16));
        gm_tnpifv20irnph t198;
        GM_ST(gm_b16_8, ((uint8_t *)&t198 + 0), t197);
        gm_b0_1 t199 = gm_f_linef_9aejd94((void *)NULL, cx, NULL, t192, t198);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t200 = gm_l7;
        gm_b16_8 t201;
        GM_ST(void *, (uint8_t *)&t201, (void *)(gm_s02uuedsru1qu));
        GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(8));
        gm_b0_1 t202 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t200, t201);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t203 = gm_l7;
        gm_b16_8 t204 = gm_l19;
        gm_tnpifv20irnph t205;
        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 0), t204);
        gm_b0_1 t206 = gm_f_linef_349v8tu((void *)NULL, cx, NULL, t203, t205);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t207 = gm_l7;
        gm_b16_8 t208 = gm_l15;
        gm_b16_8 t209 = gm_l19;
        gm_t6j6smj7qoctu t210;
        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t208);
        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 16), t209);
        gm_b0_1 t211 = gm_f_linef_o0258ot((void *)NULL, cx, NULL, t207, &t210);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t212 = gm_l7;
        gm_b16_8 t213;
        GM_ST(void *, (uint8_t *)&t213, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(1));
        gm_b0_1 t214 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t212, t213);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t215 = gm_l7;
        gm_b16_8 t216 = gm_l19;
        gm_tnpifv20irnph t217;
        GM_ST(gm_b16_8, ((uint8_t *)&t217 + 0), t216);
        gm_b0_1 t218 = gm_f_linef_jl1vuq9((void *)NULL, cx, NULL, t215, t217);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t219 = gm_l7;
        uint32_t t220 = gm_l3;
        gm_b16_8 t221 = gm_l22;
        gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
        gm_f_with_scope_o670qbc((void *)&F.l26, (void *)NULL, cx, NULL, t219, t220, t222);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t223 = gm_l1;
        GM_ST(void *, (((uint8_t *)&F.l26) + 104), t223);
    }
    {
        void * t224 = gm_l7;
        void * t225 = (void *)(((uint8_t *)t224) + 184);
        gm_b0_1 t226 = gm_f_push_pcqb56b((void *)NULL, cx, NULL, t225, &(*(gm_tnvlimrgaoadd *)((uint8_t *)&F.l26)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t227 = gm_l7;
        gm_b0_1 t228 = gm_f_ladder_36amdbn((void *)NULL, cx, NULL, t227);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t229 = gm_l7;
        void * t230 = (void *)(((uint8_t *)t229) + 184);
        gm_f_pop_g2usrvd((void *)&gm_l32, t230);
        uint8_t t231 = (uint8_t)((((uint8_t *)&gm_l32))[120] != 0);
        if (!t231) gm_trap("unwrap of null", gm_srckqq23s76kk95, 179, 15);
        memmove(((uint8_t *)&F.l27), ((uint8_t *)&gm_l32), 120);
        void * t232 = gm_l7;
        gm_b0_1 t233 = gm_f_end_scope_45ar5qv((void *)NULL, cx, NULL, t232, &(*(gm_tnvlimrgaoadd *)((uint8_t *)&F.l27)), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t234 = gm_l7;
        void * t235 = gm_l7;
        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)t235) + 168));
        uint64_t x239 = t236;
        uint64_t r237 = (uint64_t)(x239 - ((uint64_t)1ULL)); bool o238 = r237 > x239;
        if (o238) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 181, 5);
        uint64_t t240 = r237;
        GM_ST(uint64_t, (((uint8_t *)t234) + 168), t240);
        void * t241 = gm_l7;
        gm_b16_8 t242;
        GM_ST(void *, (uint8_t *)&t242, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(1));
        gm_b0_1 t243 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t241, t242);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t244 = gm_l7;
        void * t245 = gm_l7;
        uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)t245) + 168));
        uint64_t x249 = t246;
        uint64_t r247 = (uint64_t)(x249 - ((uint64_t)1ULL)); bool o248 = r247 > x249;
        if (o248) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 183, 5);
        uint64_t t250 = r247;
        GM_ST(uint64_t, (((uint8_t *)t244) + 168), t250);
        void * t251 = gm_l7;
        gm_b16_8 t252;
        GM_ST(void *, (uint8_t *)&t252, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(1));
        gm_b0_1 t253 = gm_f_line_l6u87p9((void *)NULL, cx, NULL, t251, t252);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t254 = gm_l7;
        gm_b16_8 t255 = gm_l22;
        gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&t255));
        gm_b0_1 t257 = gm_f_label_710oev4((void *)NULL, cx, NULL, t254, t256);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t258 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                if (!t258) {
                    goto gm_lb7;
                }
                uint32_t t259 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                gm_l28 = t259;
                {
                    {
                        void * t260 = gm_l7;
                        void * t261 = GM_LD(void *, ((uint8_t *)t260));
                        uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)t261) + 1144) + 2));
                        if (!t262) {
                            goto gm_lb9;
                        }
                        void * t263 = gm_l7;
                        void * t264 = GM_LD(void *, (((uint8_t *)t263) + 304));
                        uint64_t t265 = GM_LD(uint64_t, ((((uint8_t *)t263) + 304) + 8));
                        uint32_t t266 = gm_l28;
                        if ((uintptr_t)t266 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t266, t265, gm_srckqq23s76kk95, 188, 31);
                        uint8_t t267 = GM_LD(uint8_t, (((uint8_t *)t264) + (uintptr_t)t266 * 1));
                        if (!t267) {
                            goto gm_lb9;
                        }
                        {
                            void * t268 = gm_l7;
                            uint32_t t269 = gm_l28;
                            gm_b16_8 t270 = gm_f_local_lv_m2jtf0n((void *)NULL, cx, NULL, t268, t269);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t271 = gm_l7;
                            uint32_t t272 = gm_l28;
                            gm_b16_8 t273 = gm_f_safe_local_cap_babd36c((void *)NULL, cx, NULL, t271, t272);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t274;
                            GM_ST(gm_b16_8, ((uint8_t *)&t274 + 0), t270);
                            GM_ST(gm_b16_8, ((uint8_t *)&t274 + 16), t273);
                            gm_b16_8 t275 = gm_f_format_6fmdr06((void *)NULL, cx, NULL, &t274);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                            gm_b16_8 t277;
                            GM_ST(void *, (uint8_t *)&t277, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t277 + 8, (uintptr_t)(0));
                            gm_tftksr4op114e t278;
                            gm_f_whole_adt2rgo((void *)&t278, t277);
                            gm_tkhqs8s0ejlb0 t279;
                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t276);
                            GM_ST(gm_tftksr4op114e, ((uint8_t *)&t279 + 16), t278);
                            GM_ST(uint8_t, (uint8_t *)&F.l29 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l29 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l29 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l29 + 64, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l29 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tkhqs8s0ejlb0, ((uint8_t *)&F.l29 + 8), t279);
                        }
                        {
                            void * t280 = gm_l7;
                            void * t281 = gm_l0;
                            uint32_t t282 = gm_l28;
                            gm_tf0a9ejd8oemj t283 = GM_LD(gm_tf0a9ejd8oemj, ((uint8_t *)&F.l29));
                            gm_t88rcucg1b7uk t284 = GM_CONV(gm_t88rcucg1b7uk, gm_f_lc_local_ty_h13d5e6(t281, t282));
                            uint32_t t285 = gm_l3;
                            gm_t88rcucg1b7uk t286;
                            GM_ST(uint32_t, ((uint8_t *)&t286 + 0), t285);
                            gm_b16_8 t287 = gm_f_format_rslrdtj((void *)NULL, cx, NULL, t286);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
                            gm_tl874t2atnlh3 t289 = gm_l8;
                            gm_b0_1 t290 = gm_f_safe_store_mlnaclh((void *)NULL, cx, NULL, t280, &t283, t284, t288, t289);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    void * t291 = gm_l7;
                    void * t292 = gm_l7;
                    uint32_t t293 = gm_l28;
                    gm_b16_8 t294 = gm_f_local_lv_m2jtf0n((void *)NULL, cx, NULL, t292, t293);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t295 = gm_l3;
                    gm_tommf4j9upomc t296;
                    GM_ST(uint32_t, (uint8_t *)&t296 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t296 + 0), t294);
                    GM_ST(uint32_t, ((uint8_t *)&t296 + 16), t295);
                    gm_b0_1 t297 = gm_f_linef_ucgq081((void *)NULL, cx, NULL, t291, &t296);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb8:;
                goto gm_lb6;
            }
gm_lb7:;
        }
gm_lb6:;
    }
    {
        void * t298 = gm_l7;
        void * t299 = gm_l0;
        void * t300 = GM_LD(void *, (((uint8_t *)t299) + 32));
        uint64_t t301 = GM_LD(uint64_t, ((((uint8_t *)t299) + 32) + 8));
        uint32_t t302 = gm_l2;
        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srckqq23s76kk95, 195, 14);
        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t300) + (uintptr_t)t302 * 16));
        gm_b0_1 t304 = gm_f_label_710oev4((void *)NULL, cx, NULL, t298, t303);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
__attribute__((aligned(4))) void gm_f_lc_with_on_42sauhk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, uint32_t a3, gm_b16_8 a4, const void * a5, gm_b16_8 a6) {
    struct gm_fr_lc_with_on_42sauhk F;
    void * gm_l0; /* c */
    void * gm_l1; /* i */
    uint32_t gm_l2; /* l */
    uint32_t gm_l3; /* tl */
    gm_b16_8 gm_l4; /* install */
    gm_b16_8 gm_l6; /* body */
    void * gm_l7; /* fg */
    gm_tl874t2atnlh3 gm_l8; /* span */
    gm_t9805qtonbsag gm_l9; /* result */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_tp4rm55bg84ue gm_l12; /* x */
    gm_b16_8 gm_l13; /* st */
    gm_t88rcucg1b7uk gm_l14; /* sty */
    gm_b16_8 gm_l15; /* w */
    gm_b16_8 gm_l18; /* cx */
    gm_b16_8 gm_l19; /* loc */
    gm_b16_8 gm_l20; /* body_fn */
    gm_b16_8 gm_l21; /* fb */
    gm_b16_8 gm_l22; /* end */
    gm_b16_8 gm_l23; /* sp */
    gm_b16_8 gm_l24; /* sl */
    gm_b16_8 gm_l25; /* sa */
    uint32_t gm_l28; /* x */
    GM_STACK_CHECK(&F, 3838u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    memcpy(&F.l5, a5, sizeof F.l5);
    gm_l6 = a6;
    gm_t3sgnjno5kla9 gm_l30;
    gm_t5o0tpv5jka2l gm_l31;
    gm_tecves66ek1ch gm_l32;
    {
        void * t11 = gm_l0;
        void * t12 = GM_LD(void *, ((uint8_t *)t11));
        gm_l7 = t12;
        void * t13 = gm_l1;
        gm_tl874t2atnlh3 t14 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t13) + 208));
        gm_l8 = t14;
        gm_t9805qtonbsag t15;
        memset(&t15, 0, sizeof t15);
        gm_l9 = t15;
        void * t16 = gm_l0;
        void * t17 = GM_LD(void *, (((uint8_t *)t16) + 8));
        gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 72));
        gm_l10 = t18;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t19 = gm_l11;
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t21 = (t19 < t20);
                if (!t21) {
                    goto gm_lb1;
                }
                {
                    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t24 = gm_l11;
                    {
                        {
                            memmove(((uint8_t *)&gm_l12), (((uint8_t *)t22) + (uintptr_t)t24 * 20), 20);
                            uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)&gm_l12) + 4));
                            uint32_t t26 = gm_l2;
                            uint8_t t27 = ((t25 == t26));
                            if (t27) {
                                gm_t9805qtonbsag t28 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)&gm_l12) + 12));
                                gm_l9 = t28;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 129, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t29 = gm_l11;
                uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t30;
            }
        }
gm_lb1:;
        void * t31 = gm_l0;
        gm_b16_8 t32 = gm_f_lc_val_vmqlov8_sso7d0d((void *)NULL, cx, NULL, t31, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l13 = t32;
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
        gm_t88rcucg1b7uk t35 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t34, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5))));
        gm_l14 = t35;
        void * t36 = gm_l7;
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(gm_sh40na9qbga3l));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
        gm_b0_1 t38 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t39 = gm_l7;
        void * t40 = gm_l7;
        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)t40) + 168));
        uint64_t r42; bool o43 = __builtin_add_overflow(t41, ((uint64_t)1ULL), &r42);
        if (o43) gm_trap("integer overflow in `+`", gm_srckqq23s76kk95, 135, 5);
        uint64_t t44 = r42;
        GM_ST(uint64_t, (((uint8_t *)t39) + 168), t44);
        void * t45 = gm_l7;
        uint32_t t46 = gm_f_fresh_5kokjmg(t45);
        gm_t88rcucg1b7uk t47;
        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t46);
        gm_b16_8 t48 = gm_f_format_2d30afk_sso7d0d((void *)NULL, cx, NULL, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t48;
        void * t49 = gm_l7;
        gm_b16_8 t50 = gm_l15;
        gm_b16_8 t51 = gm_l15;
        gm_b16_8 t52 = gm_l15;
        gm_tfeab279c16rr t53;
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 0), t50);
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 16), t51);
        GM_ST(gm_b16_8, ((uint8_t *)&t53 + 32), t52);
        gm_b0_1 t54 = gm_f_linef_18bk901_sso7d0d((void *)NULL, cx, NULL, t49, &t53);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t55 = gm_l0;
        void * t56 = (void *)(((uint8_t *)t55) + 240);
        uint32_t t57 = gm_l3;
        void * t58 = gm_l7;
        gm_b16_8 t59 = GM_LD(gm_b16_8, (((uint8_t *)t58) + 224));
        void * t60 = gm_l7;
        gm_b16_8 t61 = GM_LD(gm_b16_8, (((uint8_t *)t60) + 224));
        gm_b16_8 t62 = gm_l15;
        gm_tnpifv20irnph t63;
        GM_ST(gm_b16_8, ((uint8_t *)&t63 + 0), t62);
        gm_b16_8 t64 = gm_f_format_4k8ifi5_sso7d0d((void *)NULL, cx, NULL, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&t64));
        gm_t9805qtonbsag t66;
        memset(&t66, 0, sizeof t66);
        gm_tso83rjb3trih t67;
        GM_ST(uint32_t, (uint8_t *)&t67 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t67 + 0), t57);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 8), t59);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 24), t61);
        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 40), t65);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t67 + 56), t66);
        gm_b0_1 t68 = gm_f_push_cej17f5_sso7d0d((void *)NULL, cx, NULL, t56, &t67);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t69 = gm_l0;
        gm_b16_8 t70 = gm_l4;
        gm_f_lc_list_68nlptp_sso7d0d((void *)&F.l16, (void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t71 = gm_l0;
        void * t72 = (void *)(((uint8_t *)t71) + 240);
        gm_f_pop_se21tqr((void *)&gm_l30, t72);
        uint8_t t73 = (uint8_t)((((uint8_t *)&gm_l30))[64] != 0);
        if (!t73) gm_trap("unwrap of null", gm_srckqq23s76kk95, 140, 12);
        memmove(((uint8_t *)&F.l17), ((uint8_t *)&gm_l30), 64);
        uint8_t t74 = (uint8_t)!((((uint8_t *)&F.l16))[0] != 0);
        if (t74) {
        } else {
            gm_t08olq97rscn3 t75 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&F.l16) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t75);
            goto gm_fdone;
        }
        gm_b16_8 t76 = GM_LD(gm_b16_8, (((uint8_t *)&F.l17) + 24));
        gm_l18 = t76;
        void * t77 = gm_l7;
        void * t78 = GM_LD(void *, ((uint8_t *)t77));
        gm_tl874t2atnlh3 t79 = gm_l8;
        gm_b16_8 t80 = gm_f_src_loc_lrhtj7i_sso7d0d((void *)NULL, cx, NULL, t78, t79);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t80;
        void * t81 = gm_l0;
        void * t82 = gm_l1;
        uint32_t t83 = gm_l2;
        uint32_t t84 = gm_l3;
        gm_b16_8 t85 = gm_l6;
        gm_f_lc_outline_body_3tbhs8l_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t81, t82, t83, t84, t85);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t86 = (uint8_t)!((((uint8_t *)&gm_l31))[0] != 0);
        if (t86) {
        } else {
            gm_t08olq97rscn3 t87 = GM_LD(gm_t08olq97rscn3, (((uint8_t *)&gm_l31) + 8));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 4, 0);
            ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 1;
            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), t87);
            goto gm_fdone;
        }
        gm_b16_8 t88 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l31) + 8));
        gm_l20 = t88;
        void * t89 = gm_l7;
        uint32_t t90 = gm_f_fresh_5kokjmg(t89);
        gm_t88rcucg1b7uk t91;
        GM_ST(uint32_t, ((uint8_t *)&t91 + 0), t90);
        gm_b16_8 t92 = gm_f_format_8ps3g8c_sso7d0d((void *)NULL, cx, NULL, t91);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l21 = t92;
        void * t93 = gm_l7;
        uint32_t t94 = gm_f_fresh_5kokjmg(t93);
        gm_t88rcucg1b7uk t95;
        GM_ST(uint32_t, ((uint8_t *)&t95 + 0), t94);
        gm_b16_8 t96 = gm_f_format_dn5pqnq_sso7d0d((void *)NULL, cx, NULL, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t96;
        void * t97 = gm_l7;
        gm_b16_8 t98 = gm_l15;
        gm_b16_8 t99 = gm_l18;
        gm_t6j6smj7qoctu t100;
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t98);
        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t99);
        gm_b0_1 t101 = gm_f_linef_a6aj1e8_sso7d0d((void *)NULL, cx, NULL, t97, &t100);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t102 = gm_l7;
        void * t103 = GM_LD(void *, ((uint8_t *)t102));
        uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t103) + 1144) + 2));
        if (t104) {
            void * t105 = gm_l7;
            gm_t88rcucg1b7uk t106 = gm_l14;
            gm_b16_8 t107 = gm_l13;
            gm_b16_8 t108 = gm_f_safe_slice_ptr_ts9m8if_sso7d0d((void *)NULL, cx, NULL, t105, t106, t107);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l23 = t108;
            void * t109 = gm_l7;
            gm_t88rcucg1b7uk t110 = gm_l14;
            gm_b16_8 t111 = gm_l13;
            gm_b16_8 t112 = gm_f_safe_slice_len_tr8o01v_sso7d0d((void *)NULL, cx, NULL, t109, t110, t111);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l24 = t112;
            void * t113 = gm_l7;
            gm_b16_8 t114 = gm_l21;
            gm_b16_8 t115 = gm_l15;
            gm_b16_8 t116 = gm_l23;
            gm_b16_8 t117 = gm_l24;
            gm_b16_8 t118 = gm_l20;
            gm_b16_8 t119 = gm_l19;
            gm_tif3elqk01bdl t120;
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 0), t114);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 16), t115);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 32), t116);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 48), t117);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 64), t118);
            GM_ST(gm_b16_8, ((uint8_t *)&t120 + 80), t119);
            gm_b0_1 t121 = gm_f_linef_mr2s60r_sso7d0d((void *)NULL, cx, NULL, t113, &t120);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t122 = gm_l7;
            gm_t88rcucg1b7uk t123 = gm_l14;
            gm_b16_8 t124 = gm_l13;
            gm_b16_8 t125 = gm_f_addr_of_hiaqkn0_sso7d0d((void *)NULL, cx, NULL, t122, t123, t124);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l25 = t125;
            void * t126 = gm_l7;
            gm_b16_8 t127 = gm_l21;
            gm_b16_8 t128 = gm_l15;
            gm_b16_8 t129 = gm_l25;
            gm_b16_8 t130 = gm_f_slice_ptr_hojfgr5_sso7d0d((void *)NULL, cx, NULL, t129);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t131 = gm_l7;
            gm_b16_8 t132 = gm_l25;
            gm_b16_8 t133 = gm_f_slice_len_a3383br_sso7d0d((void *)NULL, cx, NULL, t131, t132);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t134 = gm_l20;
            gm_b16_8 t135 = gm_l19;
            gm_tif3elqk01bdl t136;
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 0), t127);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 16), t128);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 32), t130);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 48), t133);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 64), t134);
            GM_ST(gm_b16_8, ((uint8_t *)&t136 + 80), t135);
            gm_b0_1 t137 = gm_f_linef_bpj1eli_sso7d0d((void *)NULL, cx, NULL, t126, &t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        void * t138 = gm_l7;
        gm_b16_8 t139 = gm_l21;
        gm_b16_8 t140 = gm_l21;
        gm_b16_8 t141 = gm_l21;
        gm_b16_8 t142 = gm_l21;
        gm_b16_8 t143 = gm_l18;
        gm_tud7oovfvnf43 t144;
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 0), t139);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 16), t140);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 32), t141);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 48), t142);
        GM_ST(gm_b16_8, ((uint8_t *)&t144 + 64), t143);
        gm_b0_1 t145 = gm_f_linef_5dh0opk_sso7d0d((void *)NULL, cx, NULL, t138, &t144);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t146 = gm_l7;
        gm_tl874t2atnlh3 t147 = gm_l8;
        gm_b0_1 t148 = gm_f_call_site_8n74to1_sso7d0d((void *)NULL, cx, NULL, t146, t147);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t149 = gm_l7;
        gm_b16_8 t150 = gm_l15;
        gm_b16_8 t151 = gm_l21;
        gm_t6j6smj7qoctu t152;
        GM_ST(gm_b16_8, ((uint8_t *)&t152 + 0), t150);
        GM_ST(gm_b16_8, ((uint8_t *)&t152 + 16), t151);
        gm_b0_1 t153 = gm_f_linef_1rolpcl_sso7d0d((void *)NULL, cx, NULL, t149, &t152);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t154 = gm_l7;
        gm_b16_8 t155;
        GM_ST(void *, (uint8_t *)&t155, (void *)(gm_si2pj4mpn1kn5));
        GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(10));
        gm_b0_1 t156 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t154, t155);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t157 = gm_l7;
        void * t158 = gm_l7;
        uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)t158) + 168));
        uint64_t r160; bool o161 = __builtin_add_overflow(t159, ((uint64_t)1ULL), &r160);
        if (o161) gm_trap("integer overflow in `+`", gm_srckqq23s76kk95, 161, 5);
        uint64_t t162 = r160;
        GM_ST(uint64_t, (((uint8_t *)t157) + 168), t162);
    }
    {
        void * t163 = gm_l7;
        gm_b16_8 t164 = gm_l15;
        gm_tnpifv20irnph t165;
        GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
        gm_b0_1 t166 = gm_f_linef_sno81jj_sso7d0d((void *)NULL, cx, NULL, t163, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t167 = gm_l7;
        gm_b16_8 t168 = gm_l15;
        gm_tnpifv20irnph t169;
        GM_ST(gm_b16_8, ((uint8_t *)&t169 + 0), t168);
        gm_b0_1 t170 = gm_f_linef_bi4h87v_sso7d0d((void *)NULL, cx, NULL, t167, t169);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t171 = gm_l7;
        gm_b16_8 t172 = gm_l15;
        gm_b16_8 t173 = gm_l15;
        gm_t6j6smj7qoctu t174;
        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 0), t172);
        GM_ST(gm_b16_8, ((uint8_t *)&t174 + 16), t173);
        gm_b0_1 t175 = gm_f_linef_3i1vegf_sso7d0d((void *)NULL, cx, NULL, t171, &t174);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t176 = gm_l7;
        gm_b16_8 t177 = gm_l15;
        uint32_t t178 = gm_l3;
        gm_b16_8 t179 = gm_l19;
        gm_temv198mna2jp t180;
        GM_ST(uint32_t, (uint8_t *)&t180 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t180 + 0), t177);
        GM_ST(uint32_t, ((uint8_t *)&t180 + 16), t178);
        GM_ST(gm_b16_8, ((uint8_t *)&t180 + 24), t179);
        gm_b0_1 t181 = gm_f_linef_jr0k5jv_sso7d0d((void *)NULL, cx, NULL, t176, &t180);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t182 = gm_l7;
        gm_b16_8 t183 = gm_l15;
        gm_b16_8 t184 = gm_l21;
        gm_t6j6smj7qoctu t185;
        GM_ST(gm_b16_8, ((uint8_t *)&t185 + 0), t183);
        GM_ST(gm_b16_8, ((uint8_t *)&t185 + 16), t184);
        gm_b0_1 t186 = gm_f_linef_8452eed_sso7d0d((void *)NULL, cx, NULL, t182, &t185);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t187 = gm_l7;
        gm_b16_8 t188 = gm_l15;
        gm_b16_8 t189 = gm_l19;
        gm_t6j6smj7qoctu t190;
        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 0), t188);
        GM_ST(gm_b16_8, ((uint8_t *)&t190 + 16), t189);
        gm_b0_1 t191 = gm_f_linef_b0sb1ch_sso7d0d((void *)NULL, cx, NULL, t187, &t190);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t192 = gm_l7;
        void * t193 = gm_l0;
        void * t194 = GM_LD(void *, (((uint8_t *)t193) + 32));
        uint64_t t195 = GM_LD(uint64_t, ((((uint8_t *)t193) + 32) + 8));
        uint32_t t196 = gm_l2;
        if ((uintptr_t)t196 >= (uintptr_t)(t195)) gm_trap_index((uintptr_t)t196, t195, gm_srckqq23s76kk95, 169, 30);
        gm_b16_8 t197 = GM_LD(gm_b16_8, (((uint8_t *)t194) + (uintptr_t)t196 * 16));
        gm_tnpifv20irnph t198;
        GM_ST(gm_b16_8, ((uint8_t *)&t198 + 0), t197);
        gm_b0_1 t199 = gm_f_linef_9aejd94_sso7d0d((void *)NULL, cx, NULL, t192, t198);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t200 = gm_l7;
        gm_b16_8 t201;
        GM_ST(void *, (uint8_t *)&t201, (void *)(gm_s02uuedsru1qu));
        GM_ST(uintptr_t, (uint8_t *)&t201 + 8, (uintptr_t)(8));
        gm_b0_1 t202 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t200, t201);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t203 = gm_l7;
        gm_b16_8 t204 = gm_l19;
        gm_tnpifv20irnph t205;
        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 0), t204);
        gm_b0_1 t206 = gm_f_linef_349v8tu_sso7d0d((void *)NULL, cx, NULL, t203, t205);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t207 = gm_l7;
        gm_b16_8 t208 = gm_l15;
        gm_b16_8 t209 = gm_l19;
        gm_t6j6smj7qoctu t210;
        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 0), t208);
        GM_ST(gm_b16_8, ((uint8_t *)&t210 + 16), t209);
        gm_b0_1 t211 = gm_f_linef_o0258ot_sso7d0d((void *)NULL, cx, NULL, t207, &t210);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t212 = gm_l7;
        gm_b16_8 t213;
        GM_ST(void *, (uint8_t *)&t213, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t213 + 8, (uintptr_t)(1));
        gm_b0_1 t214 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t212, t213);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t215 = gm_l7;
        gm_b16_8 t216 = gm_l19;
        gm_tnpifv20irnph t217;
        GM_ST(gm_b16_8, ((uint8_t *)&t217 + 0), t216);
        gm_b0_1 t218 = gm_f_linef_jl1vuq9_sso7d0d((void *)NULL, cx, NULL, t215, t217);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t219 = gm_l7;
        uint32_t t220 = gm_l3;
        gm_b16_8 t221 = gm_l22;
        gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&t221));
        gm_f_with_scope_o670qbc_sso7d0d((void *)&F.l26, (void *)NULL, cx, NULL, t219, t220, t222);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t223 = gm_l1;
        GM_ST(void *, (((uint8_t *)&F.l26) + 104), t223);
    }
    {
        void * t224 = gm_l7;
        void * t225 = (void *)(((uint8_t *)t224) + 184);
        gm_b0_1 t226 = gm_f_push_pcqb56b_sso7d0d((void *)NULL, cx, NULL, t225, &(*(gm_tnvlimrgaoadd *)((uint8_t *)&F.l26)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t227 = gm_l7;
        gm_b0_1 t228 = gm_f_ladder_36amdbn_sso7d0d((void *)NULL, cx, NULL, t227);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t229 = gm_l7;
        void * t230 = (void *)(((uint8_t *)t229) + 184);
        gm_f_pop_g2usrvd((void *)&gm_l32, t230);
        uint8_t t231 = (uint8_t)((((uint8_t *)&gm_l32))[120] != 0);
        if (!t231) gm_trap("unwrap of null", gm_srckqq23s76kk95, 179, 15);
        memmove(((uint8_t *)&F.l27), ((uint8_t *)&gm_l32), 120);
        void * t232 = gm_l7;
        gm_b0_1 t233 = gm_f_end_scope_45ar5qv_sso7d0d((void *)NULL, cx, NULL, t232, &(*(gm_tnvlimrgaoadd *)((uint8_t *)&F.l27)), ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t234 = gm_l7;
        void * t235 = gm_l7;
        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)t235) + 168));
        uint64_t x239 = t236;
        uint64_t r237 = (uint64_t)(x239 - ((uint64_t)1ULL)); bool o238 = r237 > x239;
        if (o238) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 181, 5);
        uint64_t t240 = r237;
        GM_ST(uint64_t, (((uint8_t *)t234) + 168), t240);
        void * t241 = gm_l7;
        gm_b16_8 t242;
        GM_ST(void *, (uint8_t *)&t242, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(1));
        gm_b0_1 t243 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t241, t242);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t244 = gm_l7;
        void * t245 = gm_l7;
        uint64_t t246 = GM_LD(uint64_t, (((uint8_t *)t245) + 168));
        uint64_t x249 = t246;
        uint64_t r247 = (uint64_t)(x249 - ((uint64_t)1ULL)); bool o248 = r247 > x249;
        if (o248) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 183, 5);
        uint64_t t250 = r247;
        GM_ST(uint64_t, (((uint8_t *)t244) + 168), t250);
        void * t251 = gm_l7;
        gm_b16_8 t252;
        GM_ST(void *, (uint8_t *)&t252, (void *)(gm_s2cuflhqkkuaq));
        GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(1));
        gm_b0_1 t253 = gm_f_line_l6u87p9_sso7d0d((void *)NULL, cx, NULL, t251, t252);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t254 = gm_l7;
        gm_b16_8 t255 = gm_l22;
        gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&t255));
        gm_b0_1 t257 = gm_f_label_710oev4_sso7d0d((void *)NULL, cx, NULL, t254, t256);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t258 = (uint8_t)((((uint8_t *)&gm_l9))[4] != 0);
                if (!t258) {
                    goto gm_lb7;
                }
                uint32_t t259 = GM_LD(uint32_t, ((uint8_t *)&gm_l9));
                gm_l28 = t259;
                {
                    {
                        void * t260 = gm_l7;
                        void * t261 = GM_LD(void *, ((uint8_t *)t260));
                        uint8_t t262 = GM_LD(uint8_t, ((((uint8_t *)t261) + 1144) + 2));
                        if (!t262) {
                            goto gm_lb9;
                        }
                        void * t263 = gm_l7;
                        void * t264 = GM_LD(void *, (((uint8_t *)t263) + 304));
                        uint64_t t265 = GM_LD(uint64_t, ((((uint8_t *)t263) + 304) + 8));
                        uint32_t t266 = gm_l28;
                        if ((uintptr_t)t266 >= (uintptr_t)(t265)) gm_trap_index((uintptr_t)t266, t265, gm_srckqq23s76kk95, 188, 31);
                        uint8_t t267 = GM_LD(uint8_t, (((uint8_t *)t264) + (uintptr_t)t266 * 1));
                        if (!t267) {
                            goto gm_lb9;
                        }
                        {
                            void * t268 = gm_l7;
                            uint32_t t269 = gm_l28;
                            gm_b16_8 t270 = gm_f_local_lv_m2jtf0n_sso7d0d((void *)NULL, cx, NULL, t268, t269);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t271 = gm_l7;
                            uint32_t t272 = gm_l28;
                            gm_b16_8 t273 = gm_f_safe_local_cap_babd36c_sso7d0d((void *)NULL, cx, NULL, t271, t272);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6j6smj7qoctu t274;
                            GM_ST(gm_b16_8, ((uint8_t *)&t274 + 0), t270);
                            GM_ST(gm_b16_8, ((uint8_t *)&t274 + 16), t273);
                            gm_b16_8 t275 = gm_f_format_6fmdr06_sso7d0d((void *)NULL, cx, NULL, &t274);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t276 = GM_LD(gm_b16_8, ((uint8_t *)&t275));
                            gm_b16_8 t277;
                            GM_ST(void *, (uint8_t *)&t277, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t277 + 8, (uintptr_t)(0));
                            gm_tftksr4op114e t278;
                            gm_f_whole_adt2rgo((void *)&t278, t277);
                            gm_tkhqs8s0ejlb0 t279;
                            GM_ST(gm_b16_8, ((uint8_t *)&t279 + 0), t276);
                            GM_ST(gm_tftksr4op114e, ((uint8_t *)&t279 + 16), t278);
                            GM_ST(uint8_t, (uint8_t *)&F.l29 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l29 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l29 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l29 + 64, 0);
                            GM_ST(uint8_t, ((uint8_t *)&F.l29 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tkhqs8s0ejlb0, ((uint8_t *)&F.l29 + 8), t279);
                        }
                        {
                            void * t280 = gm_l7;
                            void * t281 = gm_l0;
                            uint32_t t282 = gm_l28;
                            gm_tf0a9ejd8oemj t283 = GM_LD(gm_tf0a9ejd8oemj, ((uint8_t *)&F.l29));
                            gm_t88rcucg1b7uk t284 = GM_CONV(gm_t88rcucg1b7uk, gm_f_lc_local_ty_h13d5e6(t281, t282));
                            uint32_t t285 = gm_l3;
                            gm_t88rcucg1b7uk t286;
                            GM_ST(uint32_t, ((uint8_t *)&t286 + 0), t285);
                            gm_b16_8 t287 = gm_f_format_rslrdtj_sso7d0d((void *)NULL, cx, NULL, t286);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
                            gm_tl874t2atnlh3 t289 = gm_l8;
                            gm_b0_1 t290 = gm_f_safe_store_mlnaclh_sso7d0d((void *)NULL, cx, NULL, t280, &t283, t284, t288, t289);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    void * t291 = gm_l7;
                    void * t292 = gm_l7;
                    uint32_t t293 = gm_l28;
                    gm_b16_8 t294 = gm_f_local_lv_m2jtf0n_sso7d0d((void *)NULL, cx, NULL, t292, t293);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t295 = gm_l3;
                    gm_tommf4j9upomc t296;
                    GM_ST(uint32_t, (uint8_t *)&t296 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t296 + 0), t294);
                    GM_ST(uint32_t, ((uint8_t *)&t296 + 16), t295);
                    gm_b0_1 t297 = gm_f_linef_ucgq081_sso7d0d((void *)NULL, cx, NULL, t291, &t296);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb8:;
                goto gm_lb6;
            }
gm_lb7:;
        }
gm_lb6:;
    }
    {
        void * t298 = gm_l7;
        void * t299 = gm_l0;
        void * t300 = GM_LD(void *, (((uint8_t *)t299) + 32));
        uint64_t t301 = GM_LD(uint64_t, ((((uint8_t *)t299) + 32) + 8));
        uint32_t t302 = gm_l2;
        if ((uintptr_t)t302 >= (uintptr_t)(t301)) gm_trap_index((uintptr_t)t302, t301, gm_srckqq23s76kk95, 195, 14);
        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t300) + (uintptr_t)t302 * 16));
        gm_b0_1 t304 = gm_f_label_710oev4_sso7d0d((void *)NULL, cx, NULL, t298, t303);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&(*(gm_tqgtd5gtgj65s *)gm_out), 0, sizeof (*(gm_tqgtd5gtgj65s *)gm_out));
        ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out))[0] = 0;
        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tqgtd5gtgj65s *)gm_out) + 8), GM_ZERO(gm_b0_1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_lit_install_69nm74e(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lit_install_69nm74e F;
    gm_b16_8 gm_l0; /* install */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_b16_8 gm_l4; /* decls */
    GM_STACK_CHECK_SHALLOW(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t11 = gm_l0;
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
            {
                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t17 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&F.l3), (((uint8_t *)t15) + (uintptr_t)t17 * 224), 224);
                        {
                            {
                                uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)38ULL));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)&F.l3) + 16) + 0));
                                uint8_t t21 = (uint8_t)(t20 == ((uint8_t)0ULL));
                                if (!t21) {
                                    goto gm_lb7;
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb7:;
                            {
                                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                uint8_t t23 = (uint8_t)(t22 == ((uint8_t)38ULL));
                                if (!t23) {
                                    goto gm_lb8;
                                }
                                uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)&F.l3) + 16) + 0));
                                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
                                if (!t25) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t26 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l3) + 16) + 16));
                                gm_l4 = t26;
                                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint8_t t28 = ((t27 == ((uint64_t)1ULL)));
                                if (t28) {
                                    F.ret = ((uint8_t)1);
                                    goto gm_fret;
                                }
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                goto gm_lb6;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 299, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 298, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t29 = gm_l2;
            uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t30;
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
inline __attribute__((aligned(4))) gm_tve56d3t8b8jf gm_f_single_handler_jtt4kmg(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_single_handler_jtt4kmg F;
    gm_b16_8 gm_l0; /* install */
    gm_tve56d3t8b8jf gm_l1; /* found */
    int32_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l7; /* id */
    uint32_t gm_l8; /* id */
    gm_b16_8 gm_l9; /* decls */
    GM_STACK_CHECK_SHALLOW(&F, 367u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tve56d3t8b8jf gm_l10;
    gm_tve56d3t8b8jf t15;
    memset(&t15, 0, sizeof t15);
    gm_l1 = t15;
    gm_l2 = ((int32_t)0LL);
    gm_b16_8 t16 = gm_l0;
    gm_l3 = t16;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t17 = gm_l4;
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t19 = (t17 < t18);
            if (!t19) {
                goto gm_lb1;
            }
            {
                void * t20 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t22 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&F.l5), (((uint8_t *)t20) + (uintptr_t)t22 * 224), 224);
                        {
                            {
                                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)38ULL));
                                if (!t24) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l5) + 16), 80);
                                int32_t t25 = gm_l2;
                                int32_t r26; bool o27 = __builtin_add_overflow(t25, ((int32_t)1LL), &r26);
                                if (o27) gm_trap("integer overflow in `+`", gm_srckqq23s76kk95, 281, 13);
                                int32_t t28 = r26;
                                gm_l2 = t28;
                                {
                                    {
                                        {
                                            {
                                                uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                                uint8_t t30 = (uint8_t)(t29 == ((uint8_t)0ULL));
                                                if (!t30) {
                                                    goto gm_lb11;
                                                }
                                                uint32_t t31 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 16));
                                                gm_l7 = t31;
                                                goto gm_lb10;
                                            }
gm_lb11:;
                                            {
                                                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                                uint8_t t33 = (uint8_t)(t32 == ((uint8_t)1ULL));
                                                if (!t33) {
                                                    goto gm_lb12;
                                                }
                                                uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)&F.l6) + 16));
                                                gm_l7 = t34;
                                                goto gm_lb10;
                                            }
gm_lb12:;
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        uint32_t t35 = gm_l7;
                                        gm_t9805qtonbsag t36;
                                        GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t36 + 0), t35);
                                        GM_ST(uint8_t, ((uint8_t *)&t36 + 4), ((uint8_t)0));
                                        gm_tve56d3t8b8jf t37;
                                        GM_ST(uint8_t, (uint8_t *)&t37 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t37 + 10, 0);
                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t37), t36);
                                        ((uint8_t *)&t37)[8] = 1;
                                        gm_l1 = t37;
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l6) + 0));
                                        uint8_t t39 = (uint8_t)(t38 == ((uint8_t)2ULL));
                                        if (!t39) {
                                            goto gm_lb13;
                                        }
                                        gm_b16_8 t40 = GM_LD(gm_b16_8, (((uint8_t *)&F.l6) + 16));
                                        gm_l9 = t40;
                                        uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint8_t t42 = (!(t41 == ((uint64_t)1ULL)));
                                        if (t42) {
                                            gm_tve56d3t8b8jf t43;
                                            memset(&t43, 0, sizeof t43);
                                            F.ret = t43;
                                            goto gm_fret;
                                        }
                                        void * t44 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t45, gm_srckqq23s76kk95, 286, 47);
                                        uint32_t t46 = GM_LD(uint32_t, (((uint8_t *)t44) + (uintptr_t)((uint64_t)0ULL) * 4));
                                        gm_t9805qtonbsag t47;
                                        GM_ST(uint8_t, (uint8_t *)&t47 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t47 + 6, 0);
                                        GM_ST(uint32_t, ((uint8_t *)&t47 + 0), t46);
                                        GM_ST(uint8_t, ((uint8_t *)&t47 + 4), ((uint8_t)1));
                                        gm_tve56d3t8b8jf t48;
                                        GM_ST(uint8_t, (uint8_t *)&t48 + 9, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t48 + 10, 0);
                                        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t48), t47);
                                        ((uint8_t *)&t48)[8] = 1;
                                        gm_l1 = t48;
                                        goto gm_lb8;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 282, 13);
                                }
gm_lb8:;
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 279, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t49 = gm_l4;
            uint64_t t50 = (uint64_t)((uint64_t)t49 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t50;
        }
    }
gm_lb1:;
    int32_t t51 = gm_l2;
    uint8_t t52 = ((t51 == ((int32_t)1LL)));
    if (t52) {
        gm_tve56d3t8b8jf t53 = gm_l1;
        gm_l10 = t53;
    } else {
        gm_tve56d3t8b8jf t54;
        memset(&t54, 0, sizeof t54);
        gm_l10 = t54;
    }
    gm_tve56d3t8b8jf t55 = gm_l10;
    F.ret = t55;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_spec_candidate_s4f7s9u(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_spec_candidate_s4f7s9u F;
    gm_b16_8 gm_l0; /* body */
    uint64_t gm_l1; /* k */
    void * gm_l2; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 143u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l1 = t15;
    {
        for (;;) {
            uint64_t t16 = gm_l1;
            uint8_t t17 = (t16 > ((uint64_t)0ULL));
            if (!t17) {
                goto gm_lb1;
            }
            {
                uint64_t t18 = gm_l1;
                uint64_t x21 = t18;
                uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
                if (o20) gm_trap("integer overflow in `-`", gm_srckqq23s76kk95, 313, 9);
                uint64_t t22 = r19;
                gm_l1 = t22;
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t25 = gm_l1;
                if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srckqq23s76kk95, 314, 15);
                void * t26 = (void *)(((uint8_t *)t23) + (uintptr_t)t25 * 224);
                gm_l2 = t26;
                void * t27 = gm_l2;
                {
                    {
                        uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)8ULL));
                        if (!t29) {
                            goto gm_lb5;
                        }
                        uint8_t t30 = GM_LD(uint8_t, (((((uint8_t *)t27) + 16) + 16) + 0));
                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)0ULL));
                        if (!t31) {
                            goto gm_lb5;
                        }
                        void * t32 = gm_l2;
                        F.ret = t32;
                        goto gm_fret;
                    }
gm_lb5:;
                    {
                        {
                            {
                                uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
                                uint8_t t34 = (uint8_t)(t33 == ((uint8_t)25ULL));
                                if (!t34) {
                                    goto gm_lb8;
                                }
                                goto gm_lb7;
                            }
gm_lb8:;
                            {
                                uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
                                uint8_t t36 = (uint8_t)(t35 == ((uint8_t)30ULL));
                                if (!t36) {
                                    goto gm_lb9;
                                }
                                goto gm_lb7;
                            }
gm_lb9:;
                            {
                                uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
                                uint8_t t38 = (uint8_t)(t37 == ((uint8_t)0ULL));
                                if (!t38) {
                                    goto gm_lb10;
                                }
                                goto gm_lb7;
                            }
gm_lb10:;
                            {
                                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
                                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)1ULL));
                                if (!t40) {
                                    goto gm_lb11;
                                }
                                goto gm_lb7;
                            }
gm_lb11:;
                            {
                                uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)t27) + 0));
                                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)32ULL));
                                if (!t42) {
                                    goto gm_lb12;
                                }
                                goto gm_lb7;
                            }
gm_lb12:;
                            goto gm_lb6;
                        }
gm_lb7:;
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srckqq23s76kk95, 315, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    F.ret = ((void *)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
