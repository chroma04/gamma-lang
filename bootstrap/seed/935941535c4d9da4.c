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
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; } gm_c1erfstgsme_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf9so0oab5o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj45892ulfh_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { void * a[2]; } gm_t5fru0lp11n7t;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { void * a[1]; } gm_tn3r4rvlh0rsv;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; } gm_t2i8ne5ibd7v4;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t5fru0lp11n7t) == 16 && _Alignof(gm_t5fru0lp11n7t) == 8 && offsetof(gm_t5fru0lp11n7t, a) == 0, "layout of `[2]?^Expr`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; void * f1; } gm_t8ghgl2jj0qha;
typedef struct { gm_tmn7n0n9raou5 f0; void * f1; } gm_t8jsc4n9vp2ib;
typedef struct { gm_t2lqu8jsj511d a[3]; } gm_t8o2b5qnbhu2s;
typedef struct { gm_t88rcucg1b7uk f0; gm_tl874t2atnlh3 f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t pe[6]; } gm_t91vm1g0k2rpm;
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
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 a[28]; } gm_thktgfdqiu183;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; } gm_thsh8t5u55gps;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3r4rvlh0rsv) == 8 && _Alignof(gm_tn3r4rvlh0rsv) == 8 && offsetof(gm_tn3r4rvlh0rsv, a) == 0, "layout of `[1]^Expr`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2i8ne5ibd7v4) == 16 && _Alignof(gm_t2i8ne5ibd7v4) == 4 && offsetof(gm_t2i8ne5ibd7v4, f0) == 0 && offsetof(gm_t2i8ne5ibd7v4, f1) == 4, "layout of `(ty: Ty, span: Span)`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; } gm_t6htphat2tk14;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t8o2b5qnbhu2s) == 48 && _Alignof(gm_t8o2b5qnbhu2s) == 8 && offsetof(gm_t8o2b5qnbhu2s, a) == 0, "layout of `[3](u64, u64)`");
_Static_assert(sizeof(gm_t91vm1g0k2rpm) == 40 && _Alignof(gm_t91vm1g0k2rpm) == 8 && offsetof(gm_t91vm1g0k2rpm, f0) == 0 && offsetof(gm_t91vm1g0k2rpm, f1) == 4 && offsetof(gm_t91vm1g0k2rpm, f2) == 16 && offsetof(gm_t91vm1g0k2rpm, f3) == 32 && offsetof(gm_t91vm1g0k2rpm, f4) == 33, "layout of `NumericObligation`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thktgfdqiu183) == 448 && _Alignof(gm_thktgfdqiu183) == 8 && offsetof(gm_thktgfdqiu183, a) == 0, "layout of `[28]string`");
_Static_assert(sizeof(gm_thsh8t5u55gps) == 20 && _Alignof(gm_thsh8t5u55gps) == 4 && offsetof(gm_thsh8t5u55gps, f0) == 0 && offsetof(gm_thsh8t5u55gps, f1) == 4 && offsetof(gm_thsh8t5u55gps, f2) == 8, "layout of `(from: Ty, to: Ty, span: Span)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2i8ne5ibd7v4 v0; gm_thsh8t5u55gps v1; gm_t2i8ne5ibd7v4 v2; gm_t91vm1g0k2rpm v3; } f1; } gm_tpm220j5qhjke;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t6htphat2tk14) == 8 && _Alignof(gm_t6htphat2tk14) == 1 && offsetof(gm_t6htphat2tk14, f0) == 0 && offsetof(gm_t6htphat2tk14, f1) == 2 && offsetof(gm_t6htphat2tk14, f2) == 4 && offsetof(gm_t6htphat2tk14, f3) == 6, "layout of `(BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tpm220j5qhjke) == 48 && _Alignof(gm_tpm220j5qhjke) == 8 && offsetof(gm_tpm220j5qhjke, f0) == 0 && offsetof(gm_tpm220j5qhjke, f1) == 8, "layout of `Obligation`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_compound_number_binary_p7eerjs {
    gm_frame h;
    gm_trqfvmjtt4sij l24; /* stmts */
    gm_trqfvmjtt4sij l27; /* elems */
    void * ret;
};
struct gm_fr_compound_number_elem_6d1d2ni {
    gm_frame h;
    gm_tkn42u7na3t81 ret;
};
struct gm_fr_compound_number_unary_4h478fs {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* stmts */
    gm_trqfvmjtt4sij l13; /* elems */
    void * ret;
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
struct gm_fr_describe_operand_509et87 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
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
struct gm_fr_empty_slice_qm5tp1g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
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
struct gm_fr_format_1oelod5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6up4rm5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_86pfrlj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9rhpk5t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c8fgv1v {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_d0lfl1k {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_davqh84 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_gmfdekn {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_h4jcodi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_iepqo20 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jn4ifp1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ko5t8rr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mcgdakk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_mrlevsk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p0j9lf7 {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pdashts {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_vq3bur7 {
    gm_frame h;
    gm_b16_8 ret;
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
struct gm_fr_is_compound_number_kbipjl5 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_float_3jk89qu {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_math_vector_09mtuao {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_ir0h3tc_2 {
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
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_math_elem_iuerhch {
    gm_frame h;
    void * ret;
};
struct gm_fr_math_vector_conversion_0cttjm0 {
    gm_frame h;
    gm_trqfvmjtt4sij l12; /* stmts */
    gm_trqfvmjtt4sij l14; /* elems */
    void * ret;
};
struct gm_fr_math_vector_method_ko2814s {
    gm_frame h;
    gm_trqfvmjtt4sij l10; /* stmts */
    gm_trqfvmjtt4sij l24; /* elems */
    gm_t8o2b5qnbhu2s l25; /* <tmp> */
    gm_trqfvmjtt4sij l34; /* elems */
    gm_trqfvmjtt4sij l39; /* elems */
    void * ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_plain_2q99tjm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_7koe9lk {
    gm_frame h;
    gm_tpm220j5qhjke l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_emnjbt3 {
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
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_arith_op_hsstk43(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_arith_op_hsstk43_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint8_t gm_f_arity_vmamjfj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint8_t gm_f_arity_vmamjfj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_text_0ljfc0r(gm_ts6oqppjh0ba3 a0);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_builtin_a7cjd7d(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_builtin_a7cjd7d_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t15hmfia7l7vj a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_operand_509et87(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_describe_operand_509et87_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1oelod5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1oelod5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6up4rm5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6up4rm5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86pfrlj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86pfrlj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c8fgv1v(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c8fgv1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_davqh84(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_davqh84_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fjqj2pj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gmfdekn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gmfdekn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iepqo20(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iepqo20_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jn4ifp1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jn4ifp1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcgdakk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcgdakk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vq3bur7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vq3bur7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_3jk89qu(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_math_vector_09mtuao(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_signed_integer_s66djm7(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_lossless_a54o69s(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void * gm_f_math_elem_iuerhch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3);
__attribute__((aligned(4))) void * gm_f_math_elem_iuerhch_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3);
__attribute__((aligned(4))) void * gm_f_math_vector_conversion_0cttjm0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_math_vector_conversion_0cttjm0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_math_vector_method_ko2814s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_math_vector_method_ko2814s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_math_vector_parts_49c7865(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_plain_2q99tjm(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) uint8_t gm_f_require_unsigned_0fhlknt_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unify_operands_5sp7j1j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) gm_t9qkh0rsooc8d gm_f_unify_t2qjv2p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_value_arg_i5l23i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_value_arg_i5l23i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_var_kind_1sl5sig_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
extern const gm_c1erfstgsme_t gm_c1erfstgsme[1] __attribute__((aligned(8)));
extern const gm_kf9so0oab5o_t gm_kf9so0oab5o[1] __attribute__((aligned(8)));
extern const gm_kj45892ulfh_t gm_kj45892ulfh[1] __attribute__((aligned(8)));
extern const uint8_t gm_s06nnq6fe98bg[53];
extern const uint8_t gm_s25euhn4i5qkh[72];
extern const uint8_t gm_s2mtoab140jp6[4];
extern const uint8_t gm_s3vn3760p6488[103];
extern const uint8_t gm_s40upcq09aufa[39];
extern const uint8_t gm_s4pmpk07ugvq6[5];
extern const uint8_t gm_s6fdn1h3c830p[5];
extern const uint8_t gm_s6tn8kl12f5ru[27];
extern const uint8_t gm_s7lb197di7d72[37];
extern const uint8_t gm_s9lh30p1g8vti[54];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_sbb1ri5er9djq[4];
extern const uint8_t gm_sbl3pbs9195ho[4];
extern const uint8_t gm_sdinre9qvo2vq[28];
extern const uint8_t gm_se62v1mjbig2r[21];
extern const uint8_t gm_sejjhtlr11ojd[60];
extern const uint8_t gm_sf372rql24e3n[17];
extern const uint8_t gm_sffcmqsfdatal[47];
extern const uint8_t gm_sg1h22ve4uqmq[4];
extern const uint8_t gm_sgc02r26g8j6o[57];
extern const uint8_t gm_sgvnpogt67see[6];
extern const uint8_t gm_sjsojd1o1489e[34];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_sla6dgu7p35mv[31];
extern const uint8_t gm_sm3o0uerjumpm[4];
extern const uint8_t gm_snivf25e5fme8[6];
extern const uint8_t gm_sp66nadh171v3[19];
extern const uint8_t gm_sptjupp93c9n4[56];
extern const uint8_t gm_sqa5rf17c57e4[5];
extern const uint8_t gm_sqhh38dkd5qvg[43];
extern const uint8_t gm_sr486u97qk9sk[13];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srci09ctgf0djoe[];
extern const char gm_srck5orfpjti60c[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_ssnn9u3skptri[75];
extern const uint8_t gm_stoidbi3vfa99[30];
extern const gm_tmpl gm_tpl1okik3clcoee;
extern const gm_tmpl gm_tpl1qq6rf1tb5ds;
extern const gm_tmpl gm_tpl2lqr5lnbpsvm;
extern const gm_tmpl gm_tpl4phv0vr9as7f;
extern const gm_tmpl gm_tpl98as72l6ukas;
extern const gm_tmpl gm_tplb86aokjj8d2b;
extern const gm_tmpl gm_tplbo3vrh9egnst;
extern const gm_tmpl gm_tplff85tslj1ph5;
extern const gm_tmpl gm_tplftg0h8omro11;
extern const gm_tmpl gm_tplfv85d3oogq60;
extern const gm_tmpl gm_tplgj9d3igk4i62;
extern const gm_tmpl gm_tpljcgfng3gohsk;
extern const gm_tmpl gm_tplo08f1kg3k97n;
extern const gm_tmpl gm_tplovio05rtno6h;
extern const gm_tmpl gm_tplq2jm9n7vekeo;
extern const gm_tmpl gm_tplsbqgr9k4itq0;
extern const gm_tmpl gm_tplurkkmrij8g4f;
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
inline bool gm_eqbqb4gb1d92(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_block_typed_e7svg7n F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_b16_8 gm_l1; /* stmts */
    void * gm_l2; /* tail */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_tl874t2atnlh3 t5 = gm_l3;
    gm_tgabaikr08mjg t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 36, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t6 + 16), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 24), t5);
    void * t7 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kf9so0oab5o)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t8 = gm_l3;
    gm_t2utdmquh0c0o t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)47ULL));
    GM_ST(void *, ((uint8_t *)&t9 + 8), t7);
    void * t10 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t9, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_compound_number_elem_6d1d2ni F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tlcm4lvu3g1a8 gm_l2; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tb7u19loo3j87 gm_l3;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
            void * t6 = (void *)(((uint8_t *)t5) + 8);
            gm_t88rcucg1b7uk t7 = gm_l1;
            gm_f_math_vector_parts_49c7865((void *)&gm_l3, t6, GM_CONV(gm_csguankko4lmhd, t7));
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tlcm4lvu3g1a8 t9 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l3));
            gm_l2 = t9;
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l2) + 8));
            gm_tkn42u7na3t81 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t11), t10);
            ((uint8_t *)&t11)[4] = 1;
            F.ret = t11;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tkn42u7na3t81 t12;
    memset(&t12, 0, sizeof t12);
    F.ret = t12;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qm5tp1g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qm5tp1g F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1oelod5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1oelod5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgc02r26g8j6o));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljcgfng3gohsk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1oelod5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1oelod5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgc02r26g8j6o));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(56));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpljcgfng3gohsk), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6up4rm5(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6up4rm5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sla6dgu7p35mv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplftg0h8omro11), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6up4rm5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_6up4rm5 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sla6dgu7p35mv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(30));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplftg0h8omro11), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86pfrlj(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_86pfrlj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9lh30p1g8vti));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1qq6rf1tb5ds), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_86pfrlj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_86pfrlj F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9lh30p1g8vti));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(53));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl1qq6rf1tb5ds), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9rhpk5t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdinre9qvo2vq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplurkkmrij8g4f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9rhpk5t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9rhpk5t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdinre9qvo2vq));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(27));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplurkkmrij8g4f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c8fgv1v(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c8fgv1v F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sffcmqsfdatal));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_b16_8 t3 = gm_f_format_fjqj2pj((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplbo3vrh9egnst), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c8fgv1v_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c8fgv1v F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sffcmqsfdatal));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(46));
    gm_b16_8 t3 = gm_f_format_fjqj2pj_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplbo3vrh9egnst), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d0lfl1k F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stoidbi3vfa99));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl2lqr5lnbpsvm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_d0lfl1k_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_d0lfl1k F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_stoidbi3vfa99));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpl2lqr5lnbpsvm), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_davqh84(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_davqh84 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s06nnq6fe98bg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(52));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplo08f1kg3k97n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_davqh84_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_davqh84 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s06nnq6fe98bg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(52));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplo08f1kg3k97n), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gmfdekn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gmfdekn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sptjupp93c9n4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq2jm9n7vekeo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_gmfdekn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_gmfdekn F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sptjupp93c9n4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq2jm9n7vekeo), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_h4jcodi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_h4jcodi F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sqa5rf17c57e4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsbqgr9k4itq0), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iepqo20(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_iepqo20 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3vn3760p6488));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(102));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl98as72l6ukas), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_iepqo20_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_iepqo20 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3vn3760p6488));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(102));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl98as72l6ukas), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jn4ifp1(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jn4ifp1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s25euhn4i5qkh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplovio05rtno6h), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jn4ifp1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_jn4ifp1 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s25euhn4i5qkh));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(71));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplovio05rtno6h), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ko5t8rr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se62v1mjbig2r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplff85tslj1ph5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ko5t8rr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ko5t8rr F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_se62v1mjbig2r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplff85tslj1ph5), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcgdakk(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mcgdakk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s40upcq09aufa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplb86aokjj8d2b), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mcgdakk_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_mcgdakk F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s40upcq09aufa));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplb86aokjj8d2b), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mrlevsk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqhh38dkd5qvg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4phv0vr9as7f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mrlevsk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mrlevsk F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sqhh38dkd5qvg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(42));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4phv0vr9as7f), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0j9lf7 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7lb197di7d72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl1okik3clcoee), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0j9lf7_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0j9lf7 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7lb197di7d72));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(36));
    gm_b16_8 t3 = gm_f_format_65ee4ra_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tpl1okik3clcoee), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pdashts F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sejjhtlr11ojd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgj9d3igk4i62), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pdashts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pdashts F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sejjhtlr11ojd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(59));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgj9d3igk4i62), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vq3bur7(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vq3bur7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6tn8kl12f5ru));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfv85d3oogq60), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_vq3bur7_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_vq3bur7 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s6tn8kl12f5ru));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfv85d3oogq60), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_compound_number_kbipjl5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t0 */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 440);
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t3, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l2;
    uint8_t t12 = gm_f_is_math_vector_09mtuao(t10, GM_CONV(gm_csguankko4lmhd, t11));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_compound_number_kbipjl5 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t0 */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 87u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 440);
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_t88rcucg1b7uk t7 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t3, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t7;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l2;
    uint8_t t12 = gm_f_is_math_vector_09mtuao(t10, GM_CONV(gm_csguankko4lmhd, t11));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_float_3jk89qu(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_float_3jk89qu F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 86u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)3ULL));
            if (!t8) {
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
        gm_trap("no match arm matched the scrutinee", gm_srck5orfpjti60c, 10, 56);
    }
gm_lb1:;
    uint8_t t9 = gm_l2;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_math_vector_09mtuao(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_math_vector_09mtuao F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK_SHALLOW(&F, 53u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tb7u19loo3j87 gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_math_vector_parts_49c7865((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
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
        gm_trap("no match arm matched the scrutinee", gm_srck5orfpjti60c, 26, 62);
    }
gm_lb1:;
    uint8_t t8 = gm_l2;
    F.ret = t8;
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
inline __attribute__((aligned(4))) uint8_t gm_f_plain_2q99tjm(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_plain_2q99tjm F;
    void * gm_l0; /* ts */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t5 = gm_l0;
    gm_t88rcucg1b7uk t6 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t5, GM_CONV(gm_csguankko4lmhd, t6));
    {
        {
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t8 = (uint8_t)(t7 == ((uint8_t)11ULL));
            if (!t8) {
                goto gm_lb2;
            }
            uint8_t t9 = GM_LD(uint8_t, (((((uint8_t *)&gm_l3) + 8) + 12) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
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
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 251, 53);
    }
gm_lb1:;
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emnjbt3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7koe9lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7koe9lk F;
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
        gm_b16_8 t9 = gm_f_empty_slice_qm5tp1g();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_emnjbt3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emnjbt3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_emnjbt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_emnjbt3 F;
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
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_compound_number_binary_p7eerjs F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs0 */
    void * gm_l3; /* r0 */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* lhs */
    void * gm_l7; /* r */
    gm_b16_8 gm_l8; /* opn */
    gm_t88rcucg1b7uk gm_l9; /* lt */
    gm_t88rcucg1b7uk gm_l10; /* rt */
    uint8_t gm_l11; /* left_is_agg */
    gm_t88rcucg1b7uk gm_l12; /* agg */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_t88rcucg1b7uk gm_l14; /* other */
    uint8_t gm_l15; /* both */
    gm_b16_8 gm_l16; /* what */
    uint8_t gm_l17; /* shift */
    uint8_t gm_l18; /* scales */
    gm_b16_8 gm_l19; /* hint */
    gm_b16_8 gm_l20; /* l */
    gm_b16_8 gm_l21; /* rr */
    gm_b16_8 gm_l22; /* shown */
    uint64_t gm_l23; /* n */
    void * gm_l25; /* l */
    void * gm_l26; /* rv */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    void * gm_l31; /* a */
    void * gm_l32; /* b */
    void * gm_l33; /* e */
    gm_t9qkh0rsooc8d gm_l34; /* f */
    gm_ts6oqppjh0ba3 gm_l35; /* top */
    void * gm_l36; /* arr */
    GM_STACK_CHECK(&F, 3053u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l37;
    gm_tkn42u7na3t81 gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    gm_t9qkh0rsooc8d gm_l46;
    gm_tb7u19loo3j87 gm_l47;
    gm_tlcm4lvu3g1a8 gm_l48;
    uint8_t gm_l49;
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        void * t35 = (void *)(((uint8_t *)t34) + 8);
        gm_l5 = t35;
        void * t36 = gm_l2;
        gm_l6 = t36;
        void * t37 = gm_l3;
        gm_l7 = t37;
        gm_ts6oqppjh0ba3 t38 = gm_l1;
        gm_b16_8 t39 = gm_f_binop_text_0ljfc0r(t38);
        gm_l8 = t39;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 440);
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
        void * t44 = gm_l6;
        gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
        gm_t88rcucg1b7uk t46 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t41, t43, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t46;
        void * t47 = gm_l0;
        void * t48 = (void *)(((uint8_t *)t47) + 440);
        void * t49 = gm_l0;
        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
        void * t51 = gm_l7;
        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t51));
        gm_t88rcucg1b7uk t53 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t48, t50, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t53;
        void * t54 = gm_l5;
        gm_t88rcucg1b7uk t55 = gm_l9;
        uint8_t t56 = gm_f_is_error_8k27gd1(t54, GM_CONV(gm_csguankko4lmhd, t55));
        if (t56) {
            gm_l37 = ((uint8_t)1);
        } else {
            void * t57 = gm_l5;
            gm_t88rcucg1b7uk t58 = gm_l10;
            uint8_t t59 = gm_f_is_error_8k27gd1(t57, GM_CONV(gm_csguankko4lmhd, t58));
            gm_l37 = t59;
        }
        uint8_t t60 = gm_l37;
        if (t60) {
            void * t61 = gm_l0;
            void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
            gm_tl874t2atnlh3 t63 = gm_l4;
            void * t64 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t62, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t64;
            goto gm_fret;
        }
        void * t65 = gm_l0;
        gm_t88rcucg1b7uk t66 = gm_l9;
        uint8_t t67 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t65, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t67;
        uint8_t t68 = gm_l11;
        if (t68) {
            gm_t88rcucg1b7uk t69 = gm_l9;
            gm_l12 = t69;
        } else {
            gm_t88rcucg1b7uk t70 = gm_l10;
            gm_l12 = t70;
        }
        void * t71 = gm_l0;
        gm_t88rcucg1b7uk t72 = gm_l12;
        gm_tkn42u7na3t81 t73 = gm_f_compound_number_elem_6d1d2ni((void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l38 = t73;
        uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
        if (t74) {
            gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l38));
            gm_l13 = t75;
        } else {
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, (((uint8_t *)t76) + 384));
            gm_tl874t2atnlh3 t78 = gm_l4;
            void * t79 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t79;
            goto gm_fret;
        }
    }
    {
        uint8_t t80 = gm_l11;
        if (t80) {
            gm_t88rcucg1b7uk t81 = gm_l10;
            gm_l14 = t81;
        } else {
            gm_t88rcucg1b7uk t82 = gm_l9;
            gm_l14 = t82;
        }
        void * t83 = gm_l0;
        gm_t88rcucg1b7uk t84 = gm_l14;
        uint8_t t85 = gm_f_is_compound_number_kbipjl5((void *)NULL, cx, NULL, t83, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t85;
        gm_b16_8 t86;
        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sr486u97qk9sk));
        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(12));
        gm_l16 = t86;
        {
            {
                {
                    {
                        uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t88 = (uint8_t)(t87 == ((uint8_t)16ULL));
                        if (!t88) {
                            goto gm_lb4;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t90 = (uint8_t)(t89 == ((uint8_t)17ULL));
                        if (!t90) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)18ULL));
                        if (!t92) {
                            goto gm_lb6;
                        }
                        goto gm_lb3;
                    }
gm_lb6:;
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)19ULL));
                        if (!t94) {
                            goto gm_lb7;
                        }
                        goto gm_lb3;
                    }
gm_lb7:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t95 = gm_l0;
                gm_tl874t2atnlh3 t96 = gm_l4;
                gm_b16_8 t97 = gm_l16;
                gm_tnpifv20irnph t98;
                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                gm_b16_8 t99 = gm_f_format_vq3bur7((void *)NULL, cx, NULL, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                gm_b0_1 t101 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t95, t96, t100);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t102 = gm_l0;
                void * t103 = GM_LD(void *, (((uint8_t *)t102) + 384));
                gm_tl874t2atnlh3 t104 = gm_l4;
                void * t105 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t103, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t105;
                goto gm_fret;
            }
gm_lb2:;
            {
                goto gm_lb1;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 46, 5);
        }
gm_lb1:;
        gm_ts6oqppjh0ba3 t106 = gm_l1;
        gm_t9qkh0rsooc8d t107;
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t108;
        GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t110;
        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)3ULL));
        gm_ts6oqppjh0ba3 t111;
        GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t111 + 1), t107);
        gm_ts6oqppjh0ba3 t112;
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t112 + 1), t108);
        gm_ts6oqppjh0ba3 t113;
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t113 + 1), t109);
        gm_ts6oqppjh0ba3 t114;
        GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t114 + 1), t110);
        gm_t6htphat2tk14 t115;
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 0), t111);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 2), t112);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 4), t113);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 6), t114);
        uint8_t t116 = 0;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 0, ((uint8_t *)&t106))) t116 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 2, ((uint8_t *)&t106))) t116 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 4, ((uint8_t *)&t106))) t116 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 6, ((uint8_t *)&t106))) t116 = 1;
        uint8_t t117 = (uint8_t)(t116);
        if (t117) {
            void * t118 = gm_l0;
            gm_tl874t2atnlh3 t119 = gm_l4;
            gm_b16_8 t120 = gm_l8;
            gm_b16_8 t121 = gm_l16;
            gm_t6j6smj7qoctu t122;
            GM_ST(gm_b16_8, ((uint8_t *)&t122 + 0), t120);
            GM_ST(gm_b16_8, ((uint8_t *)&t122 + 16), t121);
            gm_b16_8 t123 = gm_f_format_1oelod5((void *)NULL, cx, NULL, &t122);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
            gm_b0_1 t125 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t118, t119, t124);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t126 = gm_l0;
            void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
            gm_tl874t2atnlh3 t128 = gm_l4;
            void * t129 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t129;
            goto gm_fret;
        }
    }
    {
        {
            {
                uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t131 = (uint8_t)(t130 == ((uint8_t)3ULL));
                if (!t131) {
                    goto gm_lb10;
                }
                gm_l40 = ((uint8_t)1);
                goto gm_lb9;
            }
gm_lb10:;
            {
                gm_l40 = ((uint8_t)0);
                goto gm_lb9;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 57, 14);
        }
gm_lb9:;
        uint8_t t132 = gm_l40;
        if (t132) {
            gm_l39 = ((uint8_t)1);
        } else {
            gm_ts6oqppjh0ba3 t133 = gm_l1;
            uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&t133) + 0));
            uint8_t t135 = (uint8_t)((t134 == ((uint8_t)6ULL)));
            gm_ts6oqppjh0ba3 t136;
            GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)6ULL));
            gm_l39 = t135;
        }
        uint8_t t137 = gm_l39;
        gm_l17 = t137;
        uint8_t t138 = gm_l17;
        if (t138) {
            uint8_t t139 = gm_l11;
            uint8_t t140 = (uint8_t)!t139;
            if (t140) {
                gm_l41 = ((uint8_t)1);
            } else {
                uint8_t t141 = gm_l15;
                gm_l41 = t141;
            }
            uint8_t t142 = gm_l41;
            if (t142) {
                void * t143 = gm_l0;
                gm_tl874t2atnlh3 t144 = gm_l4;
                gm_b16_8 t145;
                GM_ST(void *, (uint8_t *)&t145, (void *)(gm_ssnn9u3skptri));
                GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(74));
                gm_b0_1 t146 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t143, t144, t145);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t147 = gm_l0;
                void * t148 = GM_LD(void *, (((uint8_t *)t147) + 384));
                gm_tl874t2atnlh3 t149 = gm_l4;
                void * t150 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t150;
                goto gm_fret;
            }
            void * t151 = gm_l0;
            void * t152 = (void *)(((uint8_t *)t151) + 440);
            void * t153 = gm_l5;
            void * t154 = gm_l7;
            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t154));
            gm_t9qkh0rsooc8d t156;
            GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)1ULL));
            uint8_t t157 = gm_f_require_unsigned_0fhlknt((void *)NULL, cx, NULL, t152, t153, t155, t156);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t158 = (uint8_t)!t157;
            if (t158) {
                void * t159 = gm_l0;
                void * t160 = gm_l7;
                gm_tl874t2atnlh3 t161 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t160) + 72));
                void * t162 = gm_l0;
                gm_t88rcucg1b7uk t163 = gm_l10;
                gm_b16_8 t164 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t162, t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t165;
                GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
                gm_b16_8 t166 = gm_f_format_pdashts((void *)NULL, cx, NULL, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&t166));
                gm_b0_1 t168 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t159, t161, t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t169 = gm_l0;
                void * t170 = GM_LD(void *, (((uint8_t *)t169) + 384));
                gm_tl874t2atnlh3 t171 = gm_l4;
                void * t172 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t170, t171);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t172;
                goto gm_fret;
            }
        } else {
            uint8_t t173 = gm_l15;
            if (t173) {
                void * t174 = gm_l5;
                void * t175 = gm_l0;
                gm_t88rcucg1b7uk t176 = gm_l9;
                gm_t88rcucg1b7uk t177 = gm_l10;
                gm_tl874t2atnlh3 t178 = gm_l4;
                gm_b16_8 t179 = gm_l8;
                gm_tnpifv20irnph t180;
                GM_ST(gm_b16_8, ((uint8_t *)&t180 + 0), t179);
                gm_b16_8 t181 = gm_f_format_ko5t8rr((void *)NULL, cx, NULL, t180);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&t181));
                gm_t88rcucg1b7uk t183 = gm_f_unify_operands_5sp7j1j((void *)NULL, cx, NULL, t175, t176, t177, t178, t182);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t184 = gm_f_is_error_8k27gd1(t174, GM_CONV(gm_csguankko4lmhd, t183));
                if (t184) {
                    void * t185 = gm_l0;
                    void * t186 = GM_LD(void *, (((uint8_t *)t185) + 384));
                    gm_tl874t2atnlh3 t187 = gm_l4;
                    void * t188 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t186, t187);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t188;
                    goto gm_fret;
                }
            } else {
                {
                    {
                        uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t190 = (uint8_t)(t189 == ((uint8_t)2ULL));
                        if (!t190) {
                            goto gm_lb13;
                        }
                        gm_l43 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l43 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 72, 19);
                }
gm_lb12:;
                uint8_t t191 = gm_l43;
                if (t191) {
                    gm_l42 = ((uint8_t)1);
                } else {
                    gm_ts6oqppjh0ba3 t192 = gm_l1;
                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&t192) + 0));
                    uint8_t t194 = (uint8_t)((t193 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t195;
                    GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)4ULL));
                    if (t194) {
                        uint8_t t196 = gm_l11;
                        gm_l44 = t196;
                    } else {
                        gm_l44 = ((uint8_t)0);
                    }
                    uint8_t t197 = gm_l44;
                    gm_l42 = t197;
                }
                uint8_t t198 = gm_l42;
                gm_l18 = t198;
                uint8_t t199 = gm_l18;
                uint8_t t200 = (uint8_t)!t199;
                if (t200) {
                    {
                        {
                            uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t202 = (uint8_t)(t201 == ((uint8_t)4ULL));
                            if (!t202) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t203;
                            GM_ST(void *, (uint8_t *)&t203, (void *)(gm_sjsojd1o1489e));
                            GM_ST(uintptr_t, (uint8_t *)&t203 + 8, (uintptr_t)(33));
                            gm_l19 = t203;
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            {
                                {
                                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)0ULL));
                                    if (!t205) {
                                        goto gm_lb19;
                                    }
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)1ULL));
                                    if (!t207) {
                                        goto gm_lb20;
                                    }
                                    goto gm_lb18;
                                }
gm_lb20:;
                                goto gm_lb17;
                            }
gm_lb18:;
                            gm_b16_8 t208 = gm_l16;
                            gm_tnpifv20irnph t209;
                            GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t208);
                            gm_b16_8 t210 = gm_f_format_jn4ifp1((void *)NULL, cx, NULL, t209);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                            gm_l19 = t211;
                            goto gm_lb15;
                        }
gm_lb17:;
                        {
                            gm_b16_8 t212;
                            GM_ST(void *, (uint8_t *)&t212, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(0));
                            gm_l19 = t212;
                            goto gm_lb15;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 74, 28);
                    }
gm_lb15:;
                    void * t213 = gm_l0;
                    gm_t88rcucg1b7uk t214 = gm_l9;
                    gm_b16_8 t215 = gm_f_describe_operand_509et87((void *)NULL, cx, NULL, t213, t214);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t215;
                    void * t216 = gm_l0;
                    gm_t88rcucg1b7uk t217 = gm_l10;
                    gm_b16_8 t218 = gm_f_describe_operand_509et87((void *)NULL, cx, NULL, t216, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t218;
                    void * t219 = gm_l0;
                    gm_tl874t2atnlh3 t220 = gm_l4;
                    gm_b16_8 t221 = gm_l8;
                    void * t222 = gm_l0;
                    gm_t88rcucg1b7uk t223 = gm_l12;
                    gm_b16_8 t224 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t222, t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t225 = gm_l20;
                    gm_b16_8 t226 = gm_l21;
                    gm_b16_8 t227 = gm_l19;
                    gm_tud7oovfvnf43 t228;
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t221);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t224);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 32), t225);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 48), t226);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 64), t227);
                    gm_b16_8 t229 = gm_f_format_p0j9lf7((void *)NULL, cx, NULL, &t228);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                    gm_b0_1 t231 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t219, t220, t230);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t232 = gm_l0;
                    void * t233 = GM_LD(void *, (((uint8_t *)t232) + 384));
                    gm_tl874t2atnlh3 t234 = gm_l4;
                    void * t235 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t233, t234);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t235;
                    goto gm_fret;
                }
                void * t236 = gm_l0;
                void * t237 = (void *)(((uint8_t *)t236) + 440);
                void * t238 = gm_l5;
                gm_t88rcucg1b7uk t239 = gm_l14;
                gm_t88rcucg1b7uk t240 = gm_l13;
                gm_t9qkh0rsooc8d t241 = gm_f_unify_t2qjv2p((void *)NULL, cx, NULL, t237, t238, t239, t240);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l46 = t241;
                {
                    {
                        uint8_t t242 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                        if (t242) {
                            goto gm_lb23;
                        }
                        gm_l45 = ((uint8_t)1);
                        goto gm_lb22;
                    }
gm_lb23:;
                    {
                        gm_l45 = ((uint8_t)0);
                        goto gm_lb22;
                    }
gm_lb24:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 84, 12);
                }
gm_lb22:;
                uint8_t t243 = gm_l45;
                if (t243) {
                    void * t244 = gm_l0;
                    void * t245 = gm_l0;
                    void * t246 = (void *)(((uint8_t *)t245) + 440);
                    void * t247 = gm_l0;
                    void * t248 = GM_LD(void *, (((uint8_t *)t247) + 384));
                    gm_t88rcucg1b7uk t249 = gm_l14;
                    gm_t88rcucg1b7uk t250 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t246, t248, t249);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t251 = gm_f_describe_operand_509et87((void *)NULL, cx, NULL, t244, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t251;
                    void * t252 = gm_l0;
                    gm_tl874t2atnlh3 t253 = gm_l4;
                    gm_b16_8 t254 = gm_l8;
                    void * t255 = gm_l0;
                    gm_t88rcucg1b7uk t256 = gm_l12;
                    gm_b16_8 t257 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t255, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t258 = gm_l0;
                    gm_t88rcucg1b7uk t259 = gm_l13;
                    gm_b16_8 t260 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t258, t259);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t261 = gm_l22;
                    gm_t0uuhaljsf410 t262;
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 0), t254);
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 16), t257);
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 32), t260);
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 48), t261);
                    gm_b16_8 t263 = gm_f_format_davqh84((void *)NULL, cx, NULL, &t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t264 = GM_LD(gm_b16_8, ((uint8_t *)&t263));
                    gm_b0_1 t265 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t252, t253, t264);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t266 = gm_l0;
                    void * t267 = GM_LD(void *, (((uint8_t *)t266) + 384));
                    gm_tl874t2atnlh3 t268 = gm_l4;
                    void * t269 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t267, t268);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t269;
                    goto gm_fret;
                }
            }
        }
    }
    {
        void * t270 = gm_l0;
        void * t271 = GM_LD(void *, (((uint8_t *)t270) + 384));
        void * t272 = (void *)(((uint8_t *)t271) + 8);
        gm_t88rcucg1b7uk t273 = gm_l12;
        gm_f_math_vector_parts_49c7865((void *)&gm_l47, t272, GM_CONV(gm_csguankko4lmhd, t273));
        uint8_t t274 = (uint8_t)((((uint8_t *)&gm_l47))[16] != 0);
        if (!t274) gm_trap("unwrap of null", gm_srci09ctgf0djoe, 90, 10);
        gm_tlcm4lvu3g1a8 t275 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l47));
        gm_l48 = t275;
        uint64_t t276 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
        gm_l23 = t276;
        gm_trqfvmjtt4sij t277;
        gm_f_list_ir0h3tc_2((void *)&t277, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l24 = t277;
        void * t278 = gm_l0;
        void * t279 = gm_l6;
        void * t280 = (void *)((uint8_t *)&F.l24);
        void * t281 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t278, t279, t280);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l25 = t281;
        void * t282 = gm_l0;
        void * t283 = gm_l7;
        void * t284 = (void *)((uint8_t *)&F.l24);
        void * t285 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t282, t283, t284);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l26 = t285;
        gm_trqfvmjtt4sij t286;
        gm_f_list_vp1djv1_2((void *)&t286, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l27 = t286;
        gm_l29 = ((uint64_t)0ULL);
        uint64_t t287 = gm_l23;
        gm_l28 = t287;
        {
            for (;;) {
                uint64_t t288 = gm_l29;
                uint64_t t289 = gm_l28;
                uint8_t t290 = (t288 < t289);
                if (!t290) {
                    goto gm_lb25;
                }
                {
                    {
                        {
                            uint64_t t291 = gm_l29;
                            gm_l30 = t291;
                            uint8_t t292 = gm_l11;
                            if (t292) {
                                void * t293 = gm_l0;
                                void * t294 = gm_l25;
                                gm_t88rcucg1b7uk t295 = gm_l13;
                                uint64_t t296 = gm_l30;
                                void * t297 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t293, t294, t295, t296);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l31 = t297;
                            } else {
                                void * t298 = gm_l25;
                                gm_l31 = t298;
                            }
                            uint8_t t299 = gm_l11;
                            uint8_t t300 = (uint8_t)!t299;
                            if (t300) {
                                gm_l49 = ((uint8_t)1);
                            } else {
                                uint8_t t301 = gm_l15;
                                gm_l49 = t301;
                            }
                            uint8_t t302 = gm_l49;
                            if (t302) {
                                void * t303 = gm_l0;
                                void * t304 = gm_l26;
                                gm_t88rcucg1b7uk t305 = gm_l13;
                                uint64_t t306 = gm_l30;
                                void * t307 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t303, t304, t305, t306);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l32 = t307;
                            } else {
                                void * t308 = gm_l26;
                                gm_l32 = t308;
                            }
                            void * t309 = gm_l0;
                            void * t310 = GM_LD(void *, (((uint8_t *)t309) + 384));
                            gm_tl874t2atnlh3 t311 = gm_l4;
                            void * t312 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t310, t311);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l33 = t312;
                            uint8_t t313 = gm_l17;
                            if (t313) {
                                {
                                    void * t314 = gm_l0;
                                    void * t315 = (void *)(((uint8_t *)t314) + 536);
                                    gm_t88rcucg1b7uk t316 = gm_l13;
                                    gm_tl874t2atnlh3 t317 = gm_l4;
                                    gm_b16_8 t318 = gm_l8;
                                    gm_t91vm1g0k2rpm t319;
                                    GM_ST(uint16_t, (uint8_t *)&t319 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t319 + 36, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t319 + 0), t316);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t319 + 4), t317);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t319 + 16), t318);
                                    GM_ST(uint8_t, ((uint8_t *)&t319 + 32), ((uint8_t)1));
                                    GM_ST(uint8_t, ((uint8_t *)&t319 + 33), ((uint8_t)0));
                                    gm_tpm220j5qhjke t320;
                                    GM_ST(uint8_t, (uint8_t *)&t320 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t320 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t320 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t320 + 8), t319);
                                    gm_b0_1 t321 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t315, &t320);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    {
                                        uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t323 = (uint8_t)(t322 == ((uint8_t)3ULL));
                                        if (!t323) {
                                            goto gm_lb31;
                                        }
                                        gm_t9qkh0rsooc8d t324 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                                        gm_l34 = t324;
                                        gm_t9qkh0rsooc8d t325 = gm_l34;
                                        gm_ts6oqppjh0ba3 t326;
                                        GM_ST(uint8_t, ((uint8_t *)&t326 + 0), ((uint8_t)3ULL));
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t326 + 1), t325);
                                        gm_l35 = t326;
                                        goto gm_lb30;
                                    }
gm_lb31:;
                                    gm_ts6oqppjh0ba3 t327;
                                    GM_ST(uint8_t, (uint8_t *)&t327 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t327 + 0), ((uint8_t)6ULL));
                                    gm_l35 = t327;
                                }
gm_lb30:;
                                {
                                    gm_t88rcucg1b7uk t328 = gm_l13;
                                    gm_ts6oqppjh0ba3 t329 = gm_l35;
                                    void * t330 = gm_l31;
                                    void * t331 = gm_l32;
                                    gm_trl9d7m1k5lbd t332;
                                    GM_ST(uint16_t, (uint8_t *)&t332 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t332 + 4, 0);
                                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t332 + 0), t329);
                                    GM_ST(void *, ((uint8_t *)&t332 + 8), t330);
                                    GM_ST(void *, ((uint8_t *)&t332 + 16), t331);
                                    gm_tl874t2atnlh3 t333 = gm_l4;
                                    gm_t2utdmquh0c0o t334;
                                    memset(&t334, 0, sizeof t334);
                                    GM_ST(uint8_t, ((uint8_t *)&t334 + 0), ((uint8_t)31ULL));
                                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t334 + 8), t332);
                                    void * t335 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t328, &t334, t333);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l33 = t335;
                                }
                            } else {
                                void * t336 = gm_l0;
                                gm_ts6oqppjh0ba3 t337 = gm_l1;
                                void * t338 = gm_l31;
                                void * t339 = gm_l32;
                                gm_tl874t2atnlh3 t340 = gm_l4;
                                void * t341 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t336, t337, t338, t339, t340);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l33 = t341;
                            }
                            void * t342 = gm_l5;
                            void * t343 = gm_l33;
                            gm_t88rcucg1b7uk t344 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t343));
                            uint8_t t345 = gm_f_is_error_8k27gd1(t342, GM_CONV(gm_csguankko4lmhd, t344));
                            if (t345) {
                                void * t346 = gm_l33;
                                F.ret = t346;
                                goto gm_fret;
                            }
                            void * t347 = (void *)((uint8_t *)&F.l27);
                            void * t348 = gm_l33;
                            gm_b0_1 t349 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t347, &(*(gm_tu9od693vb52r *)((uint8_t *)t348)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb28;
                        }
gm_lb29:;
                        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 95, 5);
                    }
gm_lb28:;
                }
gm_lb27:;
                uint64_t t350 = gm_l29;
                uint64_t t351 = (uint64_t)((uint64_t)t350 + (uint64_t)((uint64_t)1ULL));
                gm_l29 = t351;
            }
        }
gm_lb25:;
    }
    {
        gm_t88rcucg1b7uk t352 = gm_l12;
        gm_b16_8 t353 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
        gm_tl874t2atnlh3 t354 = gm_l4;
        gm_t2utdmquh0c0o t355;
        memset(&t355, 0, sizeof t355);
        GM_ST(uint8_t, ((uint8_t *)&t355 + 0), ((uint8_t)37ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t355 + 8), t353);
        void * t356 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t352, &t355, t354);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l36 = t356;
        gm_t88rcucg1b7uk t357 = gm_l12;
        gm_b16_8 t358 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
        void * t359 = gm_l36;
        gm_tl874t2atnlh3 t360 = gm_l4;
        void * t361 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t357, t358, t359, t360);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t361;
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
__attribute__((aligned(4))) void * gm_f_compound_number_binary_p7eerjs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, void * a2, void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_compound_number_binary_p7eerjs F;
    void * gm_l0; /* cx */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    void * gm_l2; /* lhs0 */
    void * gm_l3; /* r0 */
    gm_tl874t2atnlh3 gm_l4; /* span */
    void * gm_l5; /* tys */
    void * gm_l6; /* lhs */
    void * gm_l7; /* r */
    gm_b16_8 gm_l8; /* opn */
    gm_t88rcucg1b7uk gm_l9; /* lt */
    gm_t88rcucg1b7uk gm_l10; /* rt */
    uint8_t gm_l11; /* left_is_agg */
    gm_t88rcucg1b7uk gm_l12; /* agg */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    gm_t88rcucg1b7uk gm_l14; /* other */
    uint8_t gm_l15; /* both */
    gm_b16_8 gm_l16; /* what */
    uint8_t gm_l17; /* shift */
    uint8_t gm_l18; /* scales */
    gm_b16_8 gm_l19; /* hint */
    gm_b16_8 gm_l20; /* l */
    gm_b16_8 gm_l21; /* rr */
    gm_b16_8 gm_l22; /* shown */
    uint64_t gm_l23; /* n */
    void * gm_l25; /* l */
    void * gm_l26; /* rv */
    uint64_t gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    uint64_t gm_l30; /* i */
    void * gm_l31; /* a */
    void * gm_l32; /* b */
    void * gm_l33; /* e */
    gm_t9qkh0rsooc8d gm_l34; /* f */
    gm_ts6oqppjh0ba3 gm_l35; /* top */
    void * gm_l36; /* arr */
    GM_STACK_CHECK(&F, 3053u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    uint8_t gm_l37;
    gm_tkn42u7na3t81 gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    uint8_t gm_l41;
    uint8_t gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    gm_t9qkh0rsooc8d gm_l46;
    gm_tb7u19loo3j87 gm_l47;
    gm_tlcm4lvu3g1a8 gm_l48;
    uint8_t gm_l49;
    {
        void * t33 = gm_l0;
        void * t34 = GM_LD(void *, (((uint8_t *)t33) + 384));
        void * t35 = (void *)(((uint8_t *)t34) + 8);
        gm_l5 = t35;
        void * t36 = gm_l2;
        gm_l6 = t36;
        void * t37 = gm_l3;
        gm_l7 = t37;
        gm_ts6oqppjh0ba3 t38 = gm_l1;
        gm_b16_8 t39 = gm_f_binop_text_0ljfc0r(t38);
        gm_l8 = t39;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 440);
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
        void * t44 = gm_l6;
        gm_t88rcucg1b7uk t45 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t44));
        gm_t88rcucg1b7uk t46 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t41, t43, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t46;
        void * t47 = gm_l0;
        void * t48 = (void *)(((uint8_t *)t47) + 440);
        void * t49 = gm_l0;
        void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
        void * t51 = gm_l7;
        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t51));
        gm_t88rcucg1b7uk t53 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t48, t50, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l10 = t53;
        void * t54 = gm_l5;
        gm_t88rcucg1b7uk t55 = gm_l9;
        uint8_t t56 = gm_f_is_error_8k27gd1(t54, GM_CONV(gm_csguankko4lmhd, t55));
        if (t56) {
            gm_l37 = ((uint8_t)1);
        } else {
            void * t57 = gm_l5;
            gm_t88rcucg1b7uk t58 = gm_l10;
            uint8_t t59 = gm_f_is_error_8k27gd1(t57, GM_CONV(gm_csguankko4lmhd, t58));
            gm_l37 = t59;
        }
        uint8_t t60 = gm_l37;
        if (t60) {
            void * t61 = gm_l0;
            void * t62 = GM_LD(void *, (((uint8_t *)t61) + 384));
            gm_tl874t2atnlh3 t63 = gm_l4;
            void * t64 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t62, t63);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t64;
            goto gm_fret;
        }
        void * t65 = gm_l0;
        gm_t88rcucg1b7uk t66 = gm_l9;
        uint8_t t67 = gm_f_is_compound_number_kbipjl5_sso7d0d((void *)NULL, cx, NULL, t65, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t67;
        uint8_t t68 = gm_l11;
        if (t68) {
            gm_t88rcucg1b7uk t69 = gm_l9;
            gm_l12 = t69;
        } else {
            gm_t88rcucg1b7uk t70 = gm_l10;
            gm_l12 = t70;
        }
        void * t71 = gm_l0;
        gm_t88rcucg1b7uk t72 = gm_l12;
        gm_tkn42u7na3t81 t73 = gm_f_compound_number_elem_6d1d2ni_sso7d0d((void *)NULL, cx, NULL, t71, t72);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l38 = t73;
        uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l38))[4] != 0);
        if (t74) {
            gm_t88rcucg1b7uk t75 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l38));
            gm_l13 = t75;
        } else {
            void * t76 = gm_l0;
            void * t77 = GM_LD(void *, (((uint8_t *)t76) + 384));
            gm_tl874t2atnlh3 t78 = gm_l4;
            void * t79 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t77, t78);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t79;
            goto gm_fret;
        }
    }
    {
        uint8_t t80 = gm_l11;
        if (t80) {
            gm_t88rcucg1b7uk t81 = gm_l10;
            gm_l14 = t81;
        } else {
            gm_t88rcucg1b7uk t82 = gm_l9;
            gm_l14 = t82;
        }
        void * t83 = gm_l0;
        gm_t88rcucg1b7uk t84 = gm_l14;
        uint8_t t85 = gm_f_is_compound_number_kbipjl5_sso7d0d((void *)NULL, cx, NULL, t83, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l15 = t85;
        gm_b16_8 t86;
        GM_ST(void *, (uint8_t *)&t86, (void *)(gm_sr486u97qk9sk));
        GM_ST(uintptr_t, (uint8_t *)&t86 + 8, (uintptr_t)(12));
        gm_l16 = t86;
        {
            {
                {
                    {
                        uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t88 = (uint8_t)(t87 == ((uint8_t)16ULL));
                        if (!t88) {
                            goto gm_lb4;
                        }
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t90 = (uint8_t)(t89 == ((uint8_t)17ULL));
                        if (!t90) {
                            goto gm_lb5;
                        }
                        goto gm_lb3;
                    }
gm_lb5:;
                    {
                        uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t92 = (uint8_t)(t91 == ((uint8_t)18ULL));
                        if (!t92) {
                            goto gm_lb6;
                        }
                        goto gm_lb3;
                    }
gm_lb6:;
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t94 = (uint8_t)(t93 == ((uint8_t)19ULL));
                        if (!t94) {
                            goto gm_lb7;
                        }
                        goto gm_lb3;
                    }
gm_lb7:;
                    goto gm_lb2;
                }
gm_lb3:;
                void * t95 = gm_l0;
                gm_tl874t2atnlh3 t96 = gm_l4;
                gm_b16_8 t97 = gm_l16;
                gm_tnpifv20irnph t98;
                GM_ST(gm_b16_8, ((uint8_t *)&t98 + 0), t97);
                gm_b16_8 t99 = gm_f_format_vq3bur7_sso7d0d((void *)NULL, cx, NULL, t98);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                gm_b0_1 t101 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t95, t96, t100);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t102 = gm_l0;
                void * t103 = GM_LD(void *, (((uint8_t *)t102) + 384));
                gm_tl874t2atnlh3 t104 = gm_l4;
                void * t105 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t105;
                goto gm_fret;
            }
gm_lb2:;
            {
                goto gm_lb1;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 46, 5);
        }
gm_lb1:;
        gm_ts6oqppjh0ba3 t106 = gm_l1;
        gm_t9qkh0rsooc8d t107;
        GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t108;
        GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t109;
        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)3ULL));
        gm_t9qkh0rsooc8d t110;
        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)3ULL));
        gm_ts6oqppjh0ba3 t111;
        GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t111 + 1), t107);
        gm_ts6oqppjh0ba3 t112;
        GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t112 + 1), t108);
        gm_ts6oqppjh0ba3 t113;
        GM_ST(uint8_t, ((uint8_t *)&t113 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t113 + 1), t109);
        gm_ts6oqppjh0ba3 t114;
        GM_ST(uint8_t, ((uint8_t *)&t114 + 0), ((uint8_t)3ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t114 + 1), t110);
        gm_t6htphat2tk14 t115;
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 0), t111);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 2), t112);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 4), t113);
        GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t115 + 6), t114);
        uint8_t t116 = 0;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 0, ((uint8_t *)&t106))) t116 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 2, ((uint8_t *)&t106))) t116 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 4, ((uint8_t *)&t106))) t116 = 1;
        if (gm_eqbqb4gb1d92(((uint8_t *)&t115) + 6, ((uint8_t *)&t106))) t116 = 1;
        uint8_t t117 = (uint8_t)(t116);
        if (t117) {
            void * t118 = gm_l0;
            gm_tl874t2atnlh3 t119 = gm_l4;
            gm_b16_8 t120 = gm_l8;
            gm_b16_8 t121 = gm_l16;
            gm_t6j6smj7qoctu t122;
            GM_ST(gm_b16_8, ((uint8_t *)&t122 + 0), t120);
            GM_ST(gm_b16_8, ((uint8_t *)&t122 + 16), t121);
            gm_b16_8 t123 = gm_f_format_1oelod5_sso7d0d((void *)NULL, cx, NULL, &t122);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
            gm_b0_1 t125 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t118, t119, t124);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t126 = gm_l0;
            void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
            gm_tl874t2atnlh3 t128 = gm_l4;
            void * t129 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t129;
            goto gm_fret;
        }
    }
    {
        {
            {
                uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                uint8_t t131 = (uint8_t)(t130 == ((uint8_t)3ULL));
                if (!t131) {
                    goto gm_lb10;
                }
                gm_l40 = ((uint8_t)1);
                goto gm_lb9;
            }
gm_lb10:;
            {
                gm_l40 = ((uint8_t)0);
                goto gm_lb9;
            }
gm_lb11:;
            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 57, 14);
        }
gm_lb9:;
        uint8_t t132 = gm_l40;
        if (t132) {
            gm_l39 = ((uint8_t)1);
        } else {
            gm_ts6oqppjh0ba3 t133 = gm_l1;
            uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&t133) + 0));
            uint8_t t135 = (uint8_t)((t134 == ((uint8_t)6ULL)));
            gm_ts6oqppjh0ba3 t136;
            GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
            GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)6ULL));
            gm_l39 = t135;
        }
        uint8_t t137 = gm_l39;
        gm_l17 = t137;
        uint8_t t138 = gm_l17;
        if (t138) {
            uint8_t t139 = gm_l11;
            uint8_t t140 = (uint8_t)!t139;
            if (t140) {
                gm_l41 = ((uint8_t)1);
            } else {
                uint8_t t141 = gm_l15;
                gm_l41 = t141;
            }
            uint8_t t142 = gm_l41;
            if (t142) {
                void * t143 = gm_l0;
                gm_tl874t2atnlh3 t144 = gm_l4;
                gm_b16_8 t145;
                GM_ST(void *, (uint8_t *)&t145, (void *)(gm_ssnn9u3skptri));
                GM_ST(uintptr_t, (uint8_t *)&t145 + 8, (uintptr_t)(74));
                gm_b0_1 t146 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t143, t144, t145);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t147 = gm_l0;
                void * t148 = GM_LD(void *, (((uint8_t *)t147) + 384));
                gm_tl874t2atnlh3 t149 = gm_l4;
                void * t150 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t148, t149);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t150;
                goto gm_fret;
            }
            void * t151 = gm_l0;
            void * t152 = (void *)(((uint8_t *)t151) + 440);
            void * t153 = gm_l5;
            void * t154 = gm_l7;
            gm_t88rcucg1b7uk t155 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t154));
            gm_t9qkh0rsooc8d t156;
            GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)1ULL));
            uint8_t t157 = gm_f_require_unsigned_0fhlknt_sso7d0d((void *)NULL, cx, NULL, t152, t153, t155, t156);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t158 = (uint8_t)!t157;
            if (t158) {
                void * t159 = gm_l0;
                void * t160 = gm_l7;
                gm_tl874t2atnlh3 t161 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t160) + 72));
                void * t162 = gm_l0;
                gm_t88rcucg1b7uk t163 = gm_l10;
                gm_b16_8 t164 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t162, t163);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_tnpifv20irnph t165;
                GM_ST(gm_b16_8, ((uint8_t *)&t165 + 0), t164);
                gm_b16_8 t166 = gm_f_format_pdashts_sso7d0d((void *)NULL, cx, NULL, t165);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&t166));
                gm_b0_1 t168 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t159, t161, t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t169 = gm_l0;
                void * t170 = GM_LD(void *, (((uint8_t *)t169) + 384));
                gm_tl874t2atnlh3 t171 = gm_l4;
                void * t172 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t170, t171);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t172;
                goto gm_fret;
            }
        } else {
            uint8_t t173 = gm_l15;
            if (t173) {
                void * t174 = gm_l5;
                void * t175 = gm_l0;
                gm_t88rcucg1b7uk t176 = gm_l9;
                gm_t88rcucg1b7uk t177 = gm_l10;
                gm_tl874t2atnlh3 t178 = gm_l4;
                gm_b16_8 t179 = gm_l8;
                gm_tnpifv20irnph t180;
                GM_ST(gm_b16_8, ((uint8_t *)&t180 + 0), t179);
                gm_b16_8 t181 = gm_f_format_ko5t8rr_sso7d0d((void *)NULL, cx, NULL, t180);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t182 = GM_LD(gm_b16_8, ((uint8_t *)&t181));
                gm_t88rcucg1b7uk t183 = gm_f_unify_operands_5sp7j1j_sso7d0d((void *)NULL, cx, NULL, t175, t176, t177, t178, t182);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t184 = gm_f_is_error_8k27gd1(t174, GM_CONV(gm_csguankko4lmhd, t183));
                if (t184) {
                    void * t185 = gm_l0;
                    void * t186 = GM_LD(void *, (((uint8_t *)t185) + 384));
                    gm_tl874t2atnlh3 t187 = gm_l4;
                    void * t188 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t186, t187);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t188;
                    goto gm_fret;
                }
            } else {
                {
                    {
                        uint8_t t189 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t190 = (uint8_t)(t189 == ((uint8_t)2ULL));
                        if (!t190) {
                            goto gm_lb13;
                        }
                        gm_l43 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l43 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 72, 19);
                }
gm_lb12:;
                uint8_t t191 = gm_l43;
                if (t191) {
                    gm_l42 = ((uint8_t)1);
                } else {
                    gm_ts6oqppjh0ba3 t192 = gm_l1;
                    uint8_t t193 = GM_LD(uint8_t, (((uint8_t *)&t192) + 0));
                    uint8_t t194 = (uint8_t)((t193 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t195;
                    GM_ST(uint8_t, (uint8_t *)&t195 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t195 + 0), ((uint8_t)4ULL));
                    if (t194) {
                        uint8_t t196 = gm_l11;
                        gm_l44 = t196;
                    } else {
                        gm_l44 = ((uint8_t)0);
                    }
                    uint8_t t197 = gm_l44;
                    gm_l42 = t197;
                }
                uint8_t t198 = gm_l42;
                gm_l18 = t198;
                uint8_t t199 = gm_l18;
                uint8_t t200 = (uint8_t)!t199;
                if (t200) {
                    {
                        {
                            uint8_t t201 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t202 = (uint8_t)(t201 == ((uint8_t)4ULL));
                            if (!t202) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t203;
                            GM_ST(void *, (uint8_t *)&t203, (void *)(gm_sjsojd1o1489e));
                            GM_ST(uintptr_t, (uint8_t *)&t203 + 8, (uintptr_t)(33));
                            gm_l19 = t203;
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            {
                                {
                                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)0ULL));
                                    if (!t205) {
                                        goto gm_lb19;
                                    }
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    uint8_t t206 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t207 = (uint8_t)(t206 == ((uint8_t)1ULL));
                                    if (!t207) {
                                        goto gm_lb20;
                                    }
                                    goto gm_lb18;
                                }
gm_lb20:;
                                goto gm_lb17;
                            }
gm_lb18:;
                            gm_b16_8 t208 = gm_l16;
                            gm_tnpifv20irnph t209;
                            GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t208);
                            gm_b16_8 t210 = gm_f_format_jn4ifp1_sso7d0d((void *)NULL, cx, NULL, t209);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                            gm_l19 = t211;
                            goto gm_lb15;
                        }
gm_lb17:;
                        {
                            gm_b16_8 t212;
                            GM_ST(void *, (uint8_t *)&t212, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(0));
                            gm_l19 = t212;
                            goto gm_lb15;
                        }
gm_lb21:;
                        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 74, 28);
                    }
gm_lb15:;
                    void * t213 = gm_l0;
                    gm_t88rcucg1b7uk t214 = gm_l9;
                    gm_b16_8 t215 = gm_f_describe_operand_509et87_sso7d0d((void *)NULL, cx, NULL, t213, t214);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l20 = t215;
                    void * t216 = gm_l0;
                    gm_t88rcucg1b7uk t217 = gm_l10;
                    gm_b16_8 t218 = gm_f_describe_operand_509et87_sso7d0d((void *)NULL, cx, NULL, t216, t217);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t218;
                    void * t219 = gm_l0;
                    gm_tl874t2atnlh3 t220 = gm_l4;
                    gm_b16_8 t221 = gm_l8;
                    void * t222 = gm_l0;
                    gm_t88rcucg1b7uk t223 = gm_l12;
                    gm_b16_8 t224 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t222, t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t225 = gm_l20;
                    gm_b16_8 t226 = gm_l21;
                    gm_b16_8 t227 = gm_l19;
                    gm_tud7oovfvnf43 t228;
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 0), t221);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 16), t224);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 32), t225);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 48), t226);
                    GM_ST(gm_b16_8, ((uint8_t *)&t228 + 64), t227);
                    gm_b16_8 t229 = gm_f_format_p0j9lf7_sso7d0d((void *)NULL, cx, NULL, &t228);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t230 = GM_LD(gm_b16_8, ((uint8_t *)&t229));
                    gm_b0_1 t231 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t219, t220, t230);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t232 = gm_l0;
                    void * t233 = GM_LD(void *, (((uint8_t *)t232) + 384));
                    gm_tl874t2atnlh3 t234 = gm_l4;
                    void * t235 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t233, t234);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t235;
                    goto gm_fret;
                }
                void * t236 = gm_l0;
                void * t237 = (void *)(((uint8_t *)t236) + 440);
                void * t238 = gm_l5;
                gm_t88rcucg1b7uk t239 = gm_l14;
                gm_t88rcucg1b7uk t240 = gm_l13;
                gm_t9qkh0rsooc8d t241 = gm_f_unify_t2qjv2p_sso7d0d((void *)NULL, cx, NULL, t237, t238, t239, t240);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l46 = t241;
                {
                    {
                        uint8_t t242 = (uint8_t)!((((uint8_t *)&gm_l46))[0] != 0);
                        if (t242) {
                            goto gm_lb23;
                        }
                        gm_l45 = ((uint8_t)1);
                        goto gm_lb22;
                    }
gm_lb23:;
                    {
                        gm_l45 = ((uint8_t)0);
                        goto gm_lb22;
                    }
gm_lb24:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 84, 12);
                }
gm_lb22:;
                uint8_t t243 = gm_l45;
                if (t243) {
                    void * t244 = gm_l0;
                    void * t245 = gm_l0;
                    void * t246 = (void *)(((uint8_t *)t245) + 440);
                    void * t247 = gm_l0;
                    void * t248 = GM_LD(void *, (((uint8_t *)t247) + 384));
                    gm_t88rcucg1b7uk t249 = gm_l14;
                    gm_t88rcucg1b7uk t250 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t246, t248, t249);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t251 = gm_f_describe_operand_509et87_sso7d0d((void *)NULL, cx, NULL, t244, t250);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l22 = t251;
                    void * t252 = gm_l0;
                    gm_tl874t2atnlh3 t253 = gm_l4;
                    gm_b16_8 t254 = gm_l8;
                    void * t255 = gm_l0;
                    gm_t88rcucg1b7uk t256 = gm_l12;
                    gm_b16_8 t257 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t255, t256);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t258 = gm_l0;
                    gm_t88rcucg1b7uk t259 = gm_l13;
                    gm_b16_8 t260 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t258, t259);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t261 = gm_l22;
                    gm_t0uuhaljsf410 t262;
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 0), t254);
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 16), t257);
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 32), t260);
                    GM_ST(gm_b16_8, ((uint8_t *)&t262 + 48), t261);
                    gm_b16_8 t263 = gm_f_format_davqh84_sso7d0d((void *)NULL, cx, NULL, &t262);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t264 = GM_LD(gm_b16_8, ((uint8_t *)&t263));
                    gm_b0_1 t265 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t252, t253, t264);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t266 = gm_l0;
                    void * t267 = GM_LD(void *, (((uint8_t *)t266) + 384));
                    gm_tl874t2atnlh3 t268 = gm_l4;
                    void * t269 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t267, t268);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t269;
                    goto gm_fret;
                }
            }
        }
    }
    {
        void * t270 = gm_l0;
        void * t271 = GM_LD(void *, (((uint8_t *)t270) + 384));
        void * t272 = (void *)(((uint8_t *)t271) + 8);
        gm_t88rcucg1b7uk t273 = gm_l12;
        gm_f_math_vector_parts_49c7865((void *)&gm_l47, t272, GM_CONV(gm_csguankko4lmhd, t273));
        uint8_t t274 = (uint8_t)((((uint8_t *)&gm_l47))[16] != 0);
        if (!t274) gm_trap("unwrap of null", gm_srci09ctgf0djoe, 90, 10);
        gm_tlcm4lvu3g1a8 t275 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l47));
        gm_l48 = t275;
        uint64_t t276 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
        gm_l23 = t276;
        gm_trqfvmjtt4sij t277;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t277, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l24 = t277;
        void * t278 = gm_l0;
        void * t279 = gm_l6;
        void * t280 = (void *)((uint8_t *)&F.l24);
        void * t281 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t278, t279, t280);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l25 = t281;
        void * t282 = gm_l0;
        void * t283 = gm_l7;
        void * t284 = (void *)((uint8_t *)&F.l24);
        void * t285 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t282, t283, t284);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l26 = t285;
        gm_trqfvmjtt4sij t286;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t286, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l27 = t286;
        gm_l29 = ((uint64_t)0ULL);
        uint64_t t287 = gm_l23;
        gm_l28 = t287;
        {
            for (;;) {
                uint64_t t288 = gm_l29;
                uint64_t t289 = gm_l28;
                uint8_t t290 = (t288 < t289);
                if (!t290) {
                    goto gm_lb25;
                }
                {
                    {
                        {
                            uint64_t t291 = gm_l29;
                            gm_l30 = t291;
                            uint8_t t292 = gm_l11;
                            if (t292) {
                                void * t293 = gm_l0;
                                void * t294 = gm_l25;
                                gm_t88rcucg1b7uk t295 = gm_l13;
                                uint64_t t296 = gm_l30;
                                void * t297 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t293, t294, t295, t296);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l31 = t297;
                            } else {
                                void * t298 = gm_l25;
                                gm_l31 = t298;
                            }
                            uint8_t t299 = gm_l11;
                            uint8_t t300 = (uint8_t)!t299;
                            if (t300) {
                                gm_l49 = ((uint8_t)1);
                            } else {
                                uint8_t t301 = gm_l15;
                                gm_l49 = t301;
                            }
                            uint8_t t302 = gm_l49;
                            if (t302) {
                                void * t303 = gm_l0;
                                void * t304 = gm_l26;
                                gm_t88rcucg1b7uk t305 = gm_l13;
                                uint64_t t306 = gm_l30;
                                void * t307 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t303, t304, t305, t306);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l32 = t307;
                            } else {
                                void * t308 = gm_l26;
                                gm_l32 = t308;
                            }
                            void * t309 = gm_l0;
                            void * t310 = GM_LD(void *, (((uint8_t *)t309) + 384));
                            gm_tl874t2atnlh3 t311 = gm_l4;
                            void * t312 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t310, t311);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l33 = t312;
                            uint8_t t313 = gm_l17;
                            if (t313) {
                                {
                                    void * t314 = gm_l0;
                                    void * t315 = (void *)(((uint8_t *)t314) + 536);
                                    gm_t88rcucg1b7uk t316 = gm_l13;
                                    gm_tl874t2atnlh3 t317 = gm_l4;
                                    gm_b16_8 t318 = gm_l8;
                                    gm_t91vm1g0k2rpm t319;
                                    GM_ST(uint16_t, (uint8_t *)&t319 + 34, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t319 + 36, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t319 + 0), t316);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t319 + 4), t317);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t319 + 16), t318);
                                    GM_ST(uint8_t, ((uint8_t *)&t319 + 32), ((uint8_t)1));
                                    GM_ST(uint8_t, ((uint8_t *)&t319 + 33), ((uint8_t)0));
                                    gm_tpm220j5qhjke t320;
                                    GM_ST(uint8_t, (uint8_t *)&t320 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t320 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t320 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t320 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t320 + 8), t319);
                                    gm_b0_1 t321 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t315, &t320);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    {
                                        uint8_t t322 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                        uint8_t t323 = (uint8_t)(t322 == ((uint8_t)3ULL));
                                        if (!t323) {
                                            goto gm_lb31;
                                        }
                                        gm_t9qkh0rsooc8d t324 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                                        gm_l34 = t324;
                                        gm_t9qkh0rsooc8d t325 = gm_l34;
                                        gm_ts6oqppjh0ba3 t326;
                                        GM_ST(uint8_t, ((uint8_t *)&t326 + 0), ((uint8_t)3ULL));
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t326 + 1), t325);
                                        gm_l35 = t326;
                                        goto gm_lb30;
                                    }
gm_lb31:;
                                    gm_ts6oqppjh0ba3 t327;
                                    GM_ST(uint8_t, (uint8_t *)&t327 + 1, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t327 + 0), ((uint8_t)6ULL));
                                    gm_l35 = t327;
                                }
gm_lb30:;
                                {
                                    gm_t88rcucg1b7uk t328 = gm_l13;
                                    gm_ts6oqppjh0ba3 t329 = gm_l35;
                                    void * t330 = gm_l31;
                                    void * t331 = gm_l32;
                                    gm_trl9d7m1k5lbd t332;
                                    GM_ST(uint16_t, (uint8_t *)&t332 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t332 + 4, 0);
                                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t332 + 0), t329);
                                    GM_ST(void *, ((uint8_t *)&t332 + 8), t330);
                                    GM_ST(void *, ((uint8_t *)&t332 + 16), t331);
                                    gm_tl874t2atnlh3 t333 = gm_l4;
                                    gm_t2utdmquh0c0o t334;
                                    memset(&t334, 0, sizeof t334);
                                    GM_ST(uint8_t, ((uint8_t *)&t334 + 0), ((uint8_t)31ULL));
                                    GM_ST(gm_trl9d7m1k5lbd, ((uint8_t *)&t334 + 8), t332);
                                    void * t335 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t328, &t334, t333);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l33 = t335;
                                }
                            } else {
                                void * t336 = gm_l0;
                                gm_ts6oqppjh0ba3 t337 = gm_l1;
                                void * t338 = gm_l31;
                                void * t339 = gm_l32;
                                gm_tl874t2atnlh3 t340 = gm_l4;
                                void * t341 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t336, t337, t338, t339, t340);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l33 = t341;
                            }
                            void * t342 = gm_l5;
                            void * t343 = gm_l33;
                            gm_t88rcucg1b7uk t344 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t343));
                            uint8_t t345 = gm_f_is_error_8k27gd1(t342, GM_CONV(gm_csguankko4lmhd, t344));
                            if (t345) {
                                void * t346 = gm_l33;
                                F.ret = t346;
                                goto gm_fret;
                            }
                            void * t347 = (void *)((uint8_t *)&F.l27);
                            void * t348 = gm_l33;
                            gm_b0_1 t349 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t347, &(*(gm_tu9od693vb52r *)((uint8_t *)t348)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb28;
                        }
gm_lb29:;
                        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 95, 5);
                    }
gm_lb28:;
                }
gm_lb27:;
                uint64_t t350 = gm_l29;
                uint64_t t351 = (uint64_t)((uint64_t)t350 + (uint64_t)((uint64_t)1ULL));
                gm_l29 = t351;
            }
        }
gm_lb25:;
    }
    {
        gm_t88rcucg1b7uk t352 = gm_l12;
        gm_b16_8 t353 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
        gm_tl874t2atnlh3 t354 = gm_l4;
        gm_t2utdmquh0c0o t355;
        memset(&t355, 0, sizeof t355);
        GM_ST(uint8_t, ((uint8_t *)&t355 + 0), ((uint8_t)37ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t355 + 8), t353);
        void * t356 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t352, &t355, t354);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l36 = t356;
        gm_t88rcucg1b7uk t357 = gm_l12;
        gm_b16_8 t358 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
        void * t359 = gm_l36;
        gm_tl874t2atnlh3 t360 = gm_l4;
        void * t361 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t357, t358, t359, t360);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t361;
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
extern __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_compound_number_elem_6d1d2ni_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_compound_number_elem_6d1d2ni F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tlcm4lvu3g1a8 gm_l2; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 133u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tb7u19loo3j87 gm_l3;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
            void * t6 = (void *)(((uint8_t *)t5) + 8);
            gm_t88rcucg1b7uk t7 = gm_l1;
            gm_f_math_vector_parts_49c7865((void *)&gm_l3, t6, GM_CONV(gm_csguankko4lmhd, t7));
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tlcm4lvu3g1a8 t9 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l3));
            gm_l2 = t9;
            gm_t88rcucg1b7uk t10 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l2) + 8));
            gm_tkn42u7na3t81 t11;
            GM_ST(uint8_t, (uint8_t *)&t11 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t11 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t11), t10);
            ((uint8_t *)&t11)[4] = 1;
            F.ret = t11;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tkn42u7na3t81 t12;
    memset(&t12, 0, sizeof t12);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_compound_number_unary_4h478fs F;
    void * gm_l0; /* cx */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* v */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_tlcm4lvu3g1a8 gm_l6; /* p */
    gm_t9qkh0rsooc8d gm_l7; /* top */
    uint8_t gm_l8; /* int_only */
    uint8_t gm_l9; /* signed_only */
    gm_b16_8 gm_l10; /* s */
    void * gm_l12; /* x */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    void * gm_l17; /* arr */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l18;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    gm_l4 = t13;
    void * t14 = gm_l0;
    void * t15 = (void *)(((uint8_t *)t14) + 440);
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 384));
    void * t18 = gm_l2;
    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
    gm_t88rcucg1b7uk t20 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t15, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t20;
    void * t21 = gm_l4;
    gm_t88rcucg1b7uk t22 = gm_l5;
    uint8_t t23 = gm_f_is_error_8k27gd1(t21, GM_CONV(gm_csguankko4lmhd, t22));
    if (t23) {
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
        gm_tl874t2atnlh3 t26 = gm_l3;
        void * t27 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t27;
        goto gm_fret;
    }
    {
        void * t28 = gm_l4;
        gm_t88rcucg1b7uk t29 = gm_l5;
        gm_f_math_vector_parts_49c7865((void *)&gm_l18, t28, GM_CONV(gm_csguankko4lmhd, t29));
    }
    uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
    if (t30) {
        gm_tlcm4lvu3g1a8 t31 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l18));
        gm_l6 = t31;
    } else {
        void * t32 = gm_l0;
        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
        gm_tl874t2atnlh3 t34 = gm_l3;
        void * t35 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t33, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t35;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t36;
    GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
    gm_l7 = t36;
    gm_l8 = ((uint8_t)0);
    gm_l9 = ((uint8_t)0);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_skolmnfc0ccbd));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
    gm_l10 = t37;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t42;
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)1ULL));
            gm_l7 = t42;
            gm_l8 = ((uint8_t)1);
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sa831sfid0hf3));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(1));
            gm_l10 = t43;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t44 = gm_l0;
            gm_tl874t2atnlh3 t45 = gm_l3;
            void * t46 = gm_l0;
            gm_t88rcucg1b7uk t47 = gm_l5;
            gm_b16_8 t48 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t49;
            GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t48);
            gm_b16_8 t50 = gm_f_format_6up4rm5((void *)NULL, cx, NULL, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
            gm_b0_1 t52 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t44, t45, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
            gm_tl874t2atnlh3 t55 = gm_l3;
            void * t56 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t56;
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 123, 5);
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t57;
        gm_f_list_ir0h3tc_2((void *)&t57, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t57;
    }
    void * t58 = gm_l0;
    void * t59 = gm_l2;
    void * t60 = (void *)((uint8_t *)&F.l11);
    void * t61 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t58, t59, t60);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t61;
    {
        gm_trqfvmjtt4sij t62;
        gm_f_list_vp1djv1_2((void *)&t62, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t62;
    }
    gm_l15 = ((uint64_t)0ULL);
    uint64_t t63 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
    gm_l14 = t63;
    {
        for (;;) {
            uint64_t t64 = gm_l15;
            uint64_t t65 = gm_l14;
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t67 = gm_l15;
                        gm_l16 = t67;
                        {
                            void * t68 = gm_l0;
                            void * t69 = (void *)(((uint8_t *)t68) + 536);
                            gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            gm_tl874t2atnlh3 t71 = gm_l3;
                            gm_b16_8 t72 = gm_l10;
                            uint8_t t73 = gm_l8;
                            uint8_t t74 = gm_l9;
                            gm_t91vm1g0k2rpm t75;
                            GM_ST(uint16_t, (uint8_t *)&t75 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t75 + 36, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t75 + 0), t70);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t75 + 4), t71);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t72);
                            GM_ST(uint8_t, ((uint8_t *)&t75 + 32), t73);
                            GM_ST(uint8_t, ((uint8_t *)&t75 + 33), t74);
                            gm_tpm220j5qhjke t76;
                            GM_ST(uint8_t, (uint8_t *)&t76 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t76 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t76 + 8), t75);
                            gm_b0_1 t77 = gm_f_push_7koe9lk((void *)NULL, cx, NULL, t69, &t76);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t78 = (void *)((uint8_t *)&F.l13);
                            gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            gm_t9qkh0rsooc8d t80 = gm_l7;
                            void * t81 = gm_l0;
                            void * t82 = gm_l12;
                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t84 = gm_l16;
                            void * t85 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t81, t82, t83, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t8ghgl2jj0qha t86;
                            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t86 + 0), t80);
                            GM_ST(void *, ((uint8_t *)&t86 + 8), t85);
                            gm_tl874t2atnlh3 t87 = gm_l3;
                            gm_t2utdmquh0c0o t88;
                            memset(&t88, 0, sizeof t88);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)30ULL));
                            GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t88 + 8), t86);
                            void * t89 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t79, &t88, t87);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t90 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t78, &(*(gm_tu9od693vb52r *)((uint8_t *)t89)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 138, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t91 = gm_l15;
            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t92;
        }
    }
gm_lb5:;
    {
        gm_t88rcucg1b7uk t93 = gm_l5;
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_tl874t2atnlh3 t95 = gm_l3;
        gm_t2utdmquh0c0o t96;
        memset(&t96, 0, sizeof t96);
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)37ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 8), t94);
        void * t97 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t93, &t96, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t97;
    }
    gm_t88rcucg1b7uk t98 = gm_l5;
    gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    void * t100 = gm_l17;
    gm_tl874t2atnlh3 t101 = gm_l3;
    void * t102 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t98, t99, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t102;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_compound_number_unary_4h478fs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_compound_number_unary_4h478fs F;
    void * gm_l0; /* cx */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* v */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* vt */
    gm_tlcm4lvu3g1a8 gm_l6; /* p */
    gm_t9qkh0rsooc8d gm_l7; /* top */
    uint8_t gm_l8; /* int_only */
    uint8_t gm_l9; /* signed_only */
    gm_b16_8 gm_l10; /* s */
    void * gm_l12; /* x */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    void * gm_l17; /* arr */
    GM_STACK_CHECK(&F, 1112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_tb7u19loo3j87 gm_l18;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    gm_l4 = t13;
    void * t14 = gm_l0;
    void * t15 = (void *)(((uint8_t *)t14) + 440);
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 384));
    void * t18 = gm_l2;
    gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t18));
    gm_t88rcucg1b7uk t20 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t15, t17, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t20;
    void * t21 = gm_l4;
    gm_t88rcucg1b7uk t22 = gm_l5;
    uint8_t t23 = gm_f_is_error_8k27gd1(t21, GM_CONV(gm_csguankko4lmhd, t22));
    if (t23) {
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
        gm_tl874t2atnlh3 t26 = gm_l3;
        void * t27 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t27;
        goto gm_fret;
    }
    {
        void * t28 = gm_l4;
        gm_t88rcucg1b7uk t29 = gm_l5;
        gm_f_math_vector_parts_49c7865((void *)&gm_l18, t28, GM_CONV(gm_csguankko4lmhd, t29));
    }
    uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
    if (t30) {
        gm_tlcm4lvu3g1a8 t31 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l18));
        gm_l6 = t31;
    } else {
        void * t32 = gm_l0;
        void * t33 = GM_LD(void *, (((uint8_t *)t32) + 384));
        gm_tl874t2atnlh3 t34 = gm_l3;
        void * t35 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t33, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t35;
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t36;
    GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
    gm_l7 = t36;
    gm_l8 = ((uint8_t)0);
    gm_l9 = ((uint8_t)0);
    gm_b16_8 t37;
    GM_ST(void *, (uint8_t *)&t37, (void *)(gm_skolmnfc0ccbd));
    GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(1));
    gm_l10 = t37;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t42;
            GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)1ULL));
            gm_l7 = t42;
            gm_l8 = ((uint8_t)1);
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sa831sfid0hf3));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(1));
            gm_l10 = t43;
            goto gm_lb1;
        }
gm_lb3:;
        {
            void * t44 = gm_l0;
            gm_tl874t2atnlh3 t45 = gm_l3;
            void * t46 = gm_l0;
            gm_t88rcucg1b7uk t47 = gm_l5;
            gm_b16_8 t48 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t46, t47);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t49;
            GM_ST(gm_b16_8, ((uint8_t *)&t49 + 0), t48);
            gm_b16_8 t50 = gm_f_format_6up4rm5_sso7d0d((void *)NULL, cx, NULL, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
            gm_b0_1 t52 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t44, t45, t51);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t53 = gm_l0;
            void * t54 = GM_LD(void *, (((uint8_t *)t53) + 384));
            gm_tl874t2atnlh3 t55 = gm_l3;
            void * t56 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t54, t55);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t56;
            goto gm_fret;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 123, 5);
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t57;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t57, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t57;
    }
    void * t58 = gm_l0;
    void * t59 = gm_l2;
    void * t60 = (void *)((uint8_t *)&F.l11);
    void * t61 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t58, t59, t60);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t61;
    {
        gm_trqfvmjtt4sij t62;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t62, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l13 = t62;
    }
    gm_l15 = ((uint64_t)0ULL);
    uint64_t t63 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
    gm_l14 = t63;
    {
        for (;;) {
            uint64_t t64 = gm_l15;
            uint64_t t65 = gm_l14;
            uint8_t t66 = (t64 < t65);
            if (!t66) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t67 = gm_l15;
                        gm_l16 = t67;
                        {
                            void * t68 = gm_l0;
                            void * t69 = (void *)(((uint8_t *)t68) + 536);
                            gm_t88rcucg1b7uk t70 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            gm_tl874t2atnlh3 t71 = gm_l3;
                            gm_b16_8 t72 = gm_l10;
                            uint8_t t73 = gm_l8;
                            uint8_t t74 = gm_l9;
                            gm_t91vm1g0k2rpm t75;
                            GM_ST(uint16_t, (uint8_t *)&t75 + 34, 0);
                            GM_ST(uint32_t, (uint8_t *)&t75 + 36, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t75 + 0), t70);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t75 + 4), t71);
                            GM_ST(gm_b16_8, ((uint8_t *)&t75 + 16), t72);
                            GM_ST(uint8_t, ((uint8_t *)&t75 + 32), t73);
                            GM_ST(uint8_t, ((uint8_t *)&t75 + 33), t74);
                            gm_tpm220j5qhjke t76;
                            GM_ST(uint8_t, (uint8_t *)&t76 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t76 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)3ULL));
                            GM_ST(gm_t91vm1g0k2rpm, ((uint8_t *)&t76 + 8), t75);
                            gm_b0_1 t77 = gm_f_push_7koe9lk_sso7d0d((void *)NULL, cx, NULL, t69, &t76);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t78 = (void *)((uint8_t *)&F.l13);
                            gm_t88rcucg1b7uk t79 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            gm_t9qkh0rsooc8d t80 = gm_l7;
                            void * t81 = gm_l0;
                            void * t82 = gm_l12;
                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t84 = gm_l16;
                            void * t85 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t81, t82, t83, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t8ghgl2jj0qha t86;
                            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t86 + 0), t80);
                            GM_ST(void *, ((uint8_t *)&t86 + 8), t85);
                            gm_tl874t2atnlh3 t87 = gm_l3;
                            gm_t2utdmquh0c0o t88;
                            memset(&t88, 0, sizeof t88);
                            GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)30ULL));
                            GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t88 + 8), t86);
                            void * t89 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t79, &t88, t87);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t90 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t78, &(*(gm_tu9od693vb52r *)((uint8_t *)t89)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 138, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t91 = gm_l15;
            uint64_t t92 = (uint64_t)((uint64_t)t91 + (uint64_t)((uint64_t)1ULL));
            gm_l15 = t92;
        }
    }
gm_lb5:;
    {
        gm_t88rcucg1b7uk t93 = gm_l5;
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
        gm_tl874t2atnlh3 t95 = gm_l3;
        gm_t2utdmquh0c0o t96;
        memset(&t96, 0, sizeof t96);
        GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)37ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t96 + 8), t94);
        void * t97 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t93, &t96, t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l17 = t97;
    }
    gm_t88rcucg1b7uk t98 = gm_l5;
    gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
    void * t100 = gm_l17;
    gm_tl874t2atnlh3 t101 = gm_l3;
    void * t102 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t98, t99, t100, t101);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t102;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_describe_operand_509et87(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_describe_operand_509et87 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_taari1s0m51a7 gm_l2;
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 440);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_taari1s0m51a7 t12 = gm_f_var_kind_1sl5sig((void *)NULL, cx, NULL, t7, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    {
        {
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sp66nadh171v3));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(18));
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (!t17) {
                goto gm_lb3;
            }
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sf372rql24e3n));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(16));
            F.ret = t20;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (t21) {
                goto gm_lb4;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 22, 5);
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 440);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    gm_t88rcucg1b7uk t27 = gm_l1;
    gm_t88rcucg1b7uk t28 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t24, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t22, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t30;
    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
    gm_b16_8 t31 = gm_f_format_h4jcodi((void *)NULL, cx, NULL, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
    F.ret = t32;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_describe_operand_509et87_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_describe_operand_509et87 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 243u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_taari1s0m51a7 gm_l2;
    void * t6 = gm_l0;
    void * t7 = (void *)(((uint8_t *)t6) + 440);
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 384));
    void * t10 = (void *)(((uint8_t *)t9) + 8);
    gm_t88rcucg1b7uk t11 = gm_l1;
    gm_taari1s0m51a7 t12 = gm_f_var_kind_1sl5sig_sso7d0d((void *)NULL, cx, NULL, t7, t10, t11);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t12;
    {
        {
            uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (!t13) {
                goto gm_lb2;
            }
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sp66nadh171v3));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(18));
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (!t17) {
                goto gm_lb3;
            }
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb3;
            }
            gm_b16_8 t20;
            GM_ST(void *, (uint8_t *)&t20, (void *)(gm_sf372rql24e3n));
            GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(16));
            F.ret = t20;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l2))[1] != 0);
            if (t21) {
                goto gm_lb4;
            }
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 22, 5);
    }
gm_lb1:;
    void * t22 = gm_l0;
    void * t23 = gm_l0;
    void * t24 = (void *)(((uint8_t *)t23) + 440);
    void * t25 = gm_l0;
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
    gm_t88rcucg1b7uk t27 = gm_l1;
    gm_t88rcucg1b7uk t28 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t24, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t22, t28);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tnpifv20irnph t30;
    GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t29);
    gm_b16_8 t31 = gm_f_format_h4jcodi_sso7d0d((void *)NULL, cx, NULL, t30);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&t31));
    F.ret = t32;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern __attribute__((aligned(4))) uint8_t gm_f_is_compound_number_kbipjl5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void * gm_f_math_elem_iuerhch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3) {
    struct gm_fr_math_elem_iuerhch F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint64_t gm_l3; /* i */
    void * gm_l4; /* index */
    GM_STACK_CHECK(&F, 364u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t6 = gm_l3;
        gm_tbil905j7kv47 t7;
        gm_f_from_u64_ud13q5v((void *)&t7, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t8 = gm_l1;
        gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t8) + 72));
        gm_t2utdmquh0c0o t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t10 + 8), t7);
        void * t11 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t5, &t10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t11;
    }
    {
        gm_t88rcucg1b7uk t12 = gm_l2;
        void * t13 = gm_l1;
        void * t14 = gm_l4;
        gm_tlcl4u558l6p5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t15 + 0), t13);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 16), ((uint8_t)0));
        void * t16 = gm_l1;
        gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t16) + 72));
        gm_t2utdmquh0c0o t18;
        memset(&t18, 0, sizeof t18);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)20ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t18 + 8), t15);
        void * t19 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t12, &t18, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t19;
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
inline __attribute__((aligned(4))) void * gm_f_math_elem_iuerhch_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint64_t a3) {
    struct gm_fr_math_elem_iuerhch F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    uint64_t gm_l3; /* i */
    void * gm_l4; /* index */
    GM_STACK_CHECK(&F, 364u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    {
        void * t2 = gm_l0;
        void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
        void * t4 = (void *)(((uint8_t *)t3) + 8);
        gm_t88rcucg1b7uk t5 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t6 = gm_l3;
        gm_tbil905j7kv47 t7;
        gm_f_from_u64_ud13q5v_sso7d0d((void *)&t7, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t8 = gm_l1;
        gm_tl874t2atnlh3 t9 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t8) + 72));
        gm_t2utdmquh0c0o t10;
        GM_ST(uint8_t, (uint8_t *)&t10 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t10 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t10 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t10 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)0ULL));
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t10 + 8), t7);
        void * t11 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t5, &t10, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t11;
    }
    {
        gm_t88rcucg1b7uk t12 = gm_l2;
        void * t13 = gm_l1;
        void * t14 = gm_l4;
        gm_tlcl4u558l6p5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 20, 0);
        GM_ST(void *, ((uint8_t *)&t15 + 0), t13);
        GM_ST(void *, ((uint8_t *)&t15 + 8), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 16), ((uint8_t)0));
        void * t16 = gm_l1;
        gm_tl874t2atnlh3 t17 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t16) + 72));
        gm_t2utdmquh0c0o t18;
        memset(&t18, 0, sizeof t18);
        GM_ST(uint8_t, ((uint8_t *)&t18 + 0), ((uint8_t)20ULL));
        GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t18 + 8), t15);
        void * t19 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t12, &t18, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t19;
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
__attribute__((aligned(4))) void * gm_f_math_vector_conversion_0cttjm0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_math_vector_conversion_0cttjm0 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* target */
    void * gm_l2; /* x */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* st */
    uint64_t gm_l6; /* n */
    gm_t88rcucg1b7uk gm_l7; /* a */
    uint64_t gm_l8; /* m */
    gm_t88rcucg1b7uk gm_l9; /* b */
    uint8_t gm_l10; /* both */
    gm_tn3r4rvlh0rsv gm_l11; /* <temporary array> */
    void * gm_l13; /* v */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    gm_tn3r4rvlh0rsv gm_l18; /* <temporary array> */
    void * gm_l19; /* arr */
    gm_b16_8 gm_l20; /* why */
    GM_STACK_CHECK(&F, 1812u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    void * gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_l4 = t21;
        void * t22 = gm_l0;
        void * t23 = (void *)(((uint8_t *)t22) + 440);
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
        void * t26 = gm_l2;
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
        gm_t88rcucg1b7uk t28 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t23, t25, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t28;
        {
            {
                void * t29 = gm_l4;
                gm_t88rcucg1b7uk t30 = gm_l1;
                uint8_t t31 = gm_f_is_math_vector_09mtuao(t29, GM_CONV(gm_csguankko4lmhd, t30));
                uint8_t t32 = (uint8_t)!t31;
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = gm_l4;
                gm_t88rcucg1b7uk t34 = gm_l5;
                uint8_t t35 = gm_f_is_math_vector_09mtuao(t33, GM_CONV(gm_csguankko4lmhd, t34));
                uint8_t t36 = (uint8_t)!t35;
                if (!t36) {
                    goto gm_lb2;
                }
                F.ret = ((void *)0);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t37 = gm_l4;
                gm_t88rcucg1b7uk t38 = gm_l5;
                gm_f_kind_jcnt4hm((void *)&gm_l22, t37, GM_CONV(gm_csguankko4lmhd, t38));
                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                if (!t40) {
                    goto gm_lb4;
                }
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                gm_l6 = t41;
                gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l22) + 8) + 8));
                gm_l7 = t42;
                {
                    {
                        {
                            void * t43 = gm_l4;
                            gm_t88rcucg1b7uk t44 = gm_l1;
                            gm_f_kind_jcnt4hm((void *)&gm_l24, t43, GM_CONV(gm_csguankko4lmhd, t44));
                        }
                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)11ULL));
                        if (!t46) {
                            goto gm_lb6;
                        }
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        gm_l8 = t47;
                        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l24) + 8) + 8));
                        gm_l9 = t48;
                        void * t49 = gm_l4;
                        gm_t88rcucg1b7uk t50 = gm_l5;
                        uint8_t t51 = gm_f_is_math_vector_09mtuao(t49, GM_CONV(gm_csguankko4lmhd, t50));
                        if (t51) {
                            void * t52 = gm_l4;
                            gm_t88rcucg1b7uk t53 = gm_l1;
                            uint8_t t54 = gm_f_is_math_vector_09mtuao(t52, GM_CONV(gm_csguankko4lmhd, t53));
                            gm_l25 = t54;
                        } else {
                            gm_l25 = ((uint8_t)0);
                        }
                        uint8_t t55 = gm_l25;
                        gm_l10 = t55;
                        {
                            {
                                uint64_t t56 = gm_l6;
                                uint64_t t57 = gm_l8;
                                uint8_t t58 = ((t56 == t57));
                                if (!t58) {
                                    goto gm_lb8;
                                }
                                gm_t88rcucg1b7uk t59 = gm_l7;
                                gm_t88rcucg1b7uk t60 = gm_l9;
                                uint8_t t61 = (gm_eq9m6mvtmgde(((uint8_t *)&t59), ((uint8_t *)&t60)));
                                if (!t61) {
                                    goto gm_lb8;
                                }
                                uint8_t t62 = gm_l10;
                                if (t62) {
                                    gm_l27 = ((uint8_t)1);
                                } else {
                                    void * t63 = gm_l4;
                                    gm_t88rcucg1b7uk t64 = gm_l5;
                                    uint8_t t65 = gm_f_plain_2q99tjm(t63, GM_CONV(gm_csguankko4lmhd, t64));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l27 = t65;
                                }
                                uint8_t t66 = gm_l27;
                                if (t66) {
                                    gm_l26 = ((uint8_t)1);
                                } else {
                                    void * t67 = gm_l4;
                                    gm_t88rcucg1b7uk t68 = gm_l1;
                                    uint8_t t69 = gm_f_plain_2q99tjm(t67, GM_CONV(gm_csguankko4lmhd, t68));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l26 = t69;
                                }
                                uint8_t t70 = gm_l26;
                                if (!t70) {
                                    goto gm_lb8;
                                }
                                gm_t88rcucg1b7uk t71 = gm_l1;
                                void * t72 = gm_l2;
                                gm_tn3r4rvlh0rsv t73;
                                GM_ST(void *, ((uint8_t *)&t73 + 0), t72);
                                gm_t15hmfia7l7vj t74;
                                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)8ULL));
                                gm_l11 = t73;
                                void * t75 = (void *)((uint8_t *)&gm_l11);
                                uint64_t t76 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t75 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
                                gm_tl874t2atnlh3 t78 = gm_l3;
                                void * t79 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t74, t71, t77, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t79;
                                goto gm_fret;
                            }
gm_lb8:;
                        }
gm_lb7:;
                        {
                            {
                                uint8_t t80 = gm_l10;
                                if (!t80) {
                                    goto gm_lb10;
                                }
                                uint64_t t81 = gm_l6;
                                uint64_t t82 = gm_l8;
                                uint8_t t83 = ((t81 == t82));
                                if (!t83) {
                                    goto gm_lb10;
                                }
                                void * t84 = gm_l0;
                                void * t85 = GM_LD(void *, (((uint8_t *)t84) + 384));
                                gm_t88rcucg1b7uk t86 = gm_l7;
                                gm_t88rcucg1b7uk t87 = gm_l9;
                                uint8_t t88 = gm_f_lossless_a54o69s(t85, GM_CONV(gm_csguankko4lmhd, t86), GM_CONV(gm_csguankko4lmhd, t87));
                                if (!t88) {
                                    goto gm_lb10;
                                }
                                {
                                    gm_trqfvmjtt4sij t89;
                                    gm_f_list_ir0h3tc_2((void *)&t89, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l12 = t89;
                                }
                                void * t90 = gm_l0;
                                void * t91 = gm_l2;
                                void * t92 = (void *)((uint8_t *)&F.l12);
                                void * t93 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t90, t91, t92);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l13 = t93;
                                {
                                    gm_trqfvmjtt4sij t94;
                                    gm_f_list_vp1djv1_2((void *)&t94, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l14 = t94;
                                }
                                gm_l16 = ((uint64_t)0ULL);
                                uint64_t t95 = gm_l6;
                                gm_l15 = t95;
                                {
                                    for (;;) {
                                        uint64_t t96 = gm_l16;
                                        uint64_t t97 = gm_l15;
                                        uint8_t t98 = (t96 < t97);
                                        if (!t98) {
                                            goto gm_lb11;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t99 = gm_l16;
                                                    gm_l17 = t99;
                                                    void * t100 = (void *)((uint8_t *)&F.l14);
                                                    gm_t88rcucg1b7uk t101 = gm_l9;
                                                    void * t102 = gm_l0;
                                                    void * t103 = gm_l13;
                                                    gm_t88rcucg1b7uk t104 = gm_l7;
                                                    uint64_t t105 = gm_l17;
                                                    gm_t15hmfia7l7vj t106;
                                                    GM_ST(uint8_t, (uint8_t *)&t106 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t106 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t106 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t106 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)0ULL));
                                                    void * t107 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t102, t103, t104, t105);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tn3r4rvlh0rsv t108;
                                                    GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                                    gm_l18 = t108;
                                                    void * t109 = (void *)((uint8_t *)&gm_l18);
                                                    uint64_t t110 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t111;
                                                    GM_ST(void *, (uint8_t *)&t111, (void *)(((uint8_t *)t109 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(t110));
                                                    gm_tl874t2atnlh3 t112 = gm_l3;
                                                    void * t113 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t106, t101, t111, t112);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t114 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t100, &(*(gm_tu9od693vb52r *)((uint8_t *)t113)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 258, 9);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        uint64_t t115 = gm_l16;
                                        uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                                        gm_l16 = t116;
                                    }
                                }
gm_lb11:;
                                {
                                    gm_t88rcucg1b7uk t117 = gm_l1;
                                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                    gm_tl874t2atnlh3 t119 = gm_l3;
                                    gm_t2utdmquh0c0o t120;
                                    memset(&t120, 0, sizeof t120);
                                    GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t120 + 8), t118);
                                    void * t121 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t117, &t120, t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t121;
                                }
                                gm_t88rcucg1b7uk t122 = gm_l1;
                                gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                void * t124 = gm_l19;
                                gm_tl874t2atnlh3 t125 = gm_l3;
                                void * t126 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t122, t123, t124, t125);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t126;
                                goto gm_fret;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        {
                            {
                                uint8_t t127 = gm_l10;
                                if (!t127) {
                                    goto gm_lb17;
                                }
                                uint64_t t128 = gm_l6;
                                uint64_t t129 = gm_l8;
                                uint8_t t130 = ((t128 == t129));
                                if (!t130) {
                                    goto gm_lb17;
                                }
                                void * t131 = gm_l0;
                                gm_t88rcucg1b7uk t132 = gm_l7;
                                gm_b16_8 t133 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t131, t132);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t134 = gm_l0;
                                gm_t88rcucg1b7uk t135 = gm_l9;
                                gm_b16_8 t136 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t134, t135);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t137;
                                GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t133);
                                GM_ST(gm_b16_8, ((uint8_t *)&t137 + 16), t136);
                                gm_b16_8 t138 = gm_f_format_mrlevsk((void *)NULL, cx, NULL, &t137);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                                gm_l20 = t139;
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_b16_8 t140;
                            GM_ST(void *, (uint8_t *)&t140, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(0));
                            gm_l20 = t140;
                        }
gm_lb16:;
                        {
                            void * t141 = gm_l0;
                            gm_tl874t2atnlh3 t142 = gm_l3;
                            void * t143 = gm_l0;
                            gm_t88rcucg1b7uk t144 = gm_l5;
                            gm_b16_8 t145 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t143, t144);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t146 = gm_l0;
                            gm_t88rcucg1b7uk t147 = gm_l1;
                            gm_b16_8 t148 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t146, t147);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t149 = gm_l20;
                            gm_tfeab279c16rr t150;
                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t145);
                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t148);
                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 32), t149);
                            gm_b16_8 t151 = gm_f_format_d0lfl1k((void *)NULL, cx, NULL, &t150);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
                            gm_b0_1 t153 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t141, t142, t152);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t154 = gm_l0;
                        void * t155 = GM_LD(void *, (((uint8_t *)t154) + 384));
                        gm_tl874t2atnlh3 t156 = gm_l3;
                        void * t157 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t155, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l23 = t157;
                        goto gm_lb5;
                    }
gm_lb6:;
                    void * t158 = gm_l0;
                    gm_tl874t2atnlh3 t159 = gm_l3;
                    void * t160 = gm_l0;
                    gm_t88rcucg1b7uk t161 = gm_l5;
                    gm_b16_8 t162 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t160, t161);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t163 = gm_l0;
                    gm_t88rcucg1b7uk t164 = gm_l1;
                    gm_b16_8 t165 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t163, t164);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t166;
                    GM_ST(gm_b16_8, ((uint8_t *)&t166 + 0), t162);
                    GM_ST(gm_b16_8, ((uint8_t *)&t166 + 16), t165);
                    gm_b16_8 t167 = gm_f_format_9rhpk5t((void *)NULL, cx, NULL, &t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&t167));
                    gm_b0_1 t169 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t158, t159, t168);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t170 = gm_l0;
                    void * t171 = GM_LD(void *, (((uint8_t *)t170) + 384));
                    gm_tl874t2atnlh3 t172 = gm_l3;
                    void * t173 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t173;
                    goto gm_fret;
                    gm_l23 = ((void *)0);
                }
gm_lb5:;
                void * t174 = gm_l23;
                gm_l21 = t174;
                goto gm_lb3;
            }
gm_lb4:;
            void * t175 = gm_l0;
            gm_tl874t2atnlh3 t176 = gm_l3;
            void * t177 = gm_l0;
            gm_t88rcucg1b7uk t178 = gm_l5;
            gm_b16_8 t179 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t177, t178);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t180 = gm_l0;
            gm_t88rcucg1b7uk t181 = gm_l1;
            gm_b16_8 t182 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t180, t181);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t183;
            GM_ST(gm_b16_8, ((uint8_t *)&t183 + 0), t179);
            GM_ST(gm_b16_8, ((uint8_t *)&t183 + 16), t182);
            gm_b16_8 t184 = gm_f_format_9rhpk5t((void *)NULL, cx, NULL, &t183);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&t184));
            gm_b0_1 t186 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t175, t176, t185);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t187 = gm_l0;
            void * t188 = GM_LD(void *, (((uint8_t *)t187) + 384));
            gm_tl874t2atnlh3 t189 = gm_l3;
            void * t190 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t188, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t190;
            goto gm_fret;
            gm_l21 = ((void *)0);
        }
gm_lb3:;
    }
    {
        void * t191 = gm_l21;
        F.ret = t191;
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
__attribute__((aligned(4))) void * gm_f_math_vector_conversion_0cttjm0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_math_vector_conversion_0cttjm0 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* target */
    void * gm_l2; /* x */
    gm_tl874t2atnlh3 gm_l3; /* span */
    void * gm_l4; /* tys */
    gm_t88rcucg1b7uk gm_l5; /* st */
    uint64_t gm_l6; /* n */
    gm_t88rcucg1b7uk gm_l7; /* a */
    uint64_t gm_l8; /* m */
    gm_t88rcucg1b7uk gm_l9; /* b */
    uint8_t gm_l10; /* both */
    gm_tn3r4rvlh0rsv gm_l11; /* <temporary array> */
    void * gm_l13; /* v */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint64_t gm_l17; /* i */
    gm_tn3r4rvlh0rsv gm_l18; /* <temporary array> */
    void * gm_l19; /* arr */
    gm_b16_8 gm_l20; /* why */
    GM_STACK_CHECK(&F, 1812u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l21;
    gm_tlehlk3mrhb8h gm_l22;
    void * gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t19 = gm_l0;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 384));
        void * t21 = (void *)(((uint8_t *)t20) + 8);
        gm_l4 = t21;
        void * t22 = gm_l0;
        void * t23 = (void *)(((uint8_t *)t22) + 440);
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
        void * t26 = gm_l2;
        gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t26));
        gm_t88rcucg1b7uk t28 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t23, t25, t27);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t28;
        {
            {
                void * t29 = gm_l4;
                gm_t88rcucg1b7uk t30 = gm_l1;
                uint8_t t31 = gm_f_is_math_vector_09mtuao(t29, GM_CONV(gm_csguankko4lmhd, t30));
                uint8_t t32 = (uint8_t)!t31;
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = gm_l4;
                gm_t88rcucg1b7uk t34 = gm_l5;
                uint8_t t35 = gm_f_is_math_vector_09mtuao(t33, GM_CONV(gm_csguankko4lmhd, t34));
                uint8_t t36 = (uint8_t)!t35;
                if (!t36) {
                    goto gm_lb2;
                }
                F.ret = ((void *)0);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        {
            {
                void * t37 = gm_l4;
                gm_t88rcucg1b7uk t38 = gm_l5;
                gm_f_kind_jcnt4hm((void *)&gm_l22, t37, GM_CONV(gm_csguankko4lmhd, t38));
                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 0));
                uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                if (!t40) {
                    goto gm_lb4;
                }
                uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                gm_l6 = t41;
                gm_t88rcucg1b7uk t42 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l22) + 8) + 8));
                gm_l7 = t42;
                {
                    {
                        {
                            void * t43 = gm_l4;
                            gm_t88rcucg1b7uk t44 = gm_l1;
                            gm_f_kind_jcnt4hm((void *)&gm_l24, t43, GM_CONV(gm_csguankko4lmhd, t44));
                        }
                        uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                        uint8_t t46 = (uint8_t)(t45 == ((uint8_t)11ULL));
                        if (!t46) {
                            goto gm_lb6;
                        }
                        uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                        gm_l8 = t47;
                        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l24) + 8) + 8));
                        gm_l9 = t48;
                        void * t49 = gm_l4;
                        gm_t88rcucg1b7uk t50 = gm_l5;
                        uint8_t t51 = gm_f_is_math_vector_09mtuao(t49, GM_CONV(gm_csguankko4lmhd, t50));
                        if (t51) {
                            void * t52 = gm_l4;
                            gm_t88rcucg1b7uk t53 = gm_l1;
                            uint8_t t54 = gm_f_is_math_vector_09mtuao(t52, GM_CONV(gm_csguankko4lmhd, t53));
                            gm_l25 = t54;
                        } else {
                            gm_l25 = ((uint8_t)0);
                        }
                        uint8_t t55 = gm_l25;
                        gm_l10 = t55;
                        {
                            {
                                uint64_t t56 = gm_l6;
                                uint64_t t57 = gm_l8;
                                uint8_t t58 = ((t56 == t57));
                                if (!t58) {
                                    goto gm_lb8;
                                }
                                gm_t88rcucg1b7uk t59 = gm_l7;
                                gm_t88rcucg1b7uk t60 = gm_l9;
                                uint8_t t61 = (gm_eq9m6mvtmgde(((uint8_t *)&t59), ((uint8_t *)&t60)));
                                if (!t61) {
                                    goto gm_lb8;
                                }
                                uint8_t t62 = gm_l10;
                                if (t62) {
                                    gm_l27 = ((uint8_t)1);
                                } else {
                                    void * t63 = gm_l4;
                                    gm_t88rcucg1b7uk t64 = gm_l5;
                                    uint8_t t65 = gm_f_plain_2q99tjm(t63, GM_CONV(gm_csguankko4lmhd, t64));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l27 = t65;
                                }
                                uint8_t t66 = gm_l27;
                                if (t66) {
                                    gm_l26 = ((uint8_t)1);
                                } else {
                                    void * t67 = gm_l4;
                                    gm_t88rcucg1b7uk t68 = gm_l1;
                                    uint8_t t69 = gm_f_plain_2q99tjm(t67, GM_CONV(gm_csguankko4lmhd, t68));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l26 = t69;
                                }
                                uint8_t t70 = gm_l26;
                                if (!t70) {
                                    goto gm_lb8;
                                }
                                gm_t88rcucg1b7uk t71 = gm_l1;
                                void * t72 = gm_l2;
                                gm_tn3r4rvlh0rsv t73;
                                GM_ST(void *, ((uint8_t *)&t73 + 0), t72);
                                gm_t15hmfia7l7vj t74;
                                GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t74 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)8ULL));
                                gm_l11 = t73;
                                void * t75 = (void *)((uint8_t *)&gm_l11);
                                uint64_t t76 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(((uint8_t *)t75 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(t76));
                                gm_tl874t2atnlh3 t78 = gm_l3;
                                void * t79 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t74, t71, t77, t78);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t79;
                                goto gm_fret;
                            }
gm_lb8:;
                        }
gm_lb7:;
                        {
                            {
                                uint8_t t80 = gm_l10;
                                if (!t80) {
                                    goto gm_lb10;
                                }
                                uint64_t t81 = gm_l6;
                                uint64_t t82 = gm_l8;
                                uint8_t t83 = ((t81 == t82));
                                if (!t83) {
                                    goto gm_lb10;
                                }
                                void * t84 = gm_l0;
                                void * t85 = GM_LD(void *, (((uint8_t *)t84) + 384));
                                gm_t88rcucg1b7uk t86 = gm_l7;
                                gm_t88rcucg1b7uk t87 = gm_l9;
                                uint8_t t88 = gm_f_lossless_a54o69s(t85, GM_CONV(gm_csguankko4lmhd, t86), GM_CONV(gm_csguankko4lmhd, t87));
                                if (!t88) {
                                    goto gm_lb10;
                                }
                                {
                                    gm_trqfvmjtt4sij t89;
                                    gm_f_list_ir0h3tc_2_sso7d0d((void *)&t89, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l12 = t89;
                                }
                                void * t90 = gm_l0;
                                void * t91 = gm_l2;
                                void * t92 = (void *)((uint8_t *)&F.l12);
                                void * t93 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t90, t91, t92);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l13 = t93;
                                {
                                    gm_trqfvmjtt4sij t94;
                                    gm_f_list_vp1djv1_2_sso7d0d((void *)&t94, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l14 = t94;
                                }
                                gm_l16 = ((uint64_t)0ULL);
                                uint64_t t95 = gm_l6;
                                gm_l15 = t95;
                                {
                                    for (;;) {
                                        uint64_t t96 = gm_l16;
                                        uint64_t t97 = gm_l15;
                                        uint8_t t98 = (t96 < t97);
                                        if (!t98) {
                                            goto gm_lb11;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t99 = gm_l16;
                                                    gm_l17 = t99;
                                                    void * t100 = (void *)((uint8_t *)&F.l14);
                                                    gm_t88rcucg1b7uk t101 = gm_l9;
                                                    void * t102 = gm_l0;
                                                    void * t103 = gm_l13;
                                                    gm_t88rcucg1b7uk t104 = gm_l7;
                                                    uint64_t t105 = gm_l17;
                                                    gm_t15hmfia7l7vj t106;
                                                    GM_ST(uint8_t, (uint8_t *)&t106 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t106 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t106 + 4, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t106 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)0ULL));
                                                    void * t107 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t102, t103, t104, t105);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tn3r4rvlh0rsv t108;
                                                    GM_ST(void *, ((uint8_t *)&t108 + 0), t107);
                                                    gm_l18 = t108;
                                                    void * t109 = (void *)((uint8_t *)&gm_l18);
                                                    uint64_t t110 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t111;
                                                    GM_ST(void *, (uint8_t *)&t111, (void *)(((uint8_t *)t109 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(t110));
                                                    gm_tl874t2atnlh3 t112 = gm_l3;
                                                    void * t113 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t106, t101, t111, t112);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t114 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t100, &(*(gm_tu9od693vb52r *)((uint8_t *)t113)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb14;
                                                }
gm_lb15:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 258, 9);
                                            }
gm_lb14:;
                                        }
gm_lb13:;
                                        uint64_t t115 = gm_l16;
                                        uint64_t t116 = (uint64_t)((uint64_t)t115 + (uint64_t)((uint64_t)1ULL));
                                        gm_l16 = t116;
                                    }
                                }
gm_lb11:;
                                {
                                    gm_t88rcucg1b7uk t117 = gm_l1;
                                    gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                    gm_tl874t2atnlh3 t119 = gm_l3;
                                    gm_t2utdmquh0c0o t120;
                                    memset(&t120, 0, sizeof t120);
                                    GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t120 + 8), t118);
                                    void * t121 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t117, &t120, t119);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t121;
                                }
                                gm_t88rcucg1b7uk t122 = gm_l1;
                                gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                void * t124 = gm_l19;
                                gm_tl874t2atnlh3 t125 = gm_l3;
                                void * t126 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t122, t123, t124, t125);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t126;
                                goto gm_fret;
                            }
gm_lb10:;
                        }
gm_lb9:;
                        {
                            {
                                uint8_t t127 = gm_l10;
                                if (!t127) {
                                    goto gm_lb17;
                                }
                                uint64_t t128 = gm_l6;
                                uint64_t t129 = gm_l8;
                                uint8_t t130 = ((t128 == t129));
                                if (!t130) {
                                    goto gm_lb17;
                                }
                                void * t131 = gm_l0;
                                gm_t88rcucg1b7uk t132 = gm_l7;
                                gm_b16_8 t133 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t131, t132);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t134 = gm_l0;
                                gm_t88rcucg1b7uk t135 = gm_l9;
                                gm_b16_8 t136 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t134, t135);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6j6smj7qoctu t137;
                                GM_ST(gm_b16_8, ((uint8_t *)&t137 + 0), t133);
                                GM_ST(gm_b16_8, ((uint8_t *)&t137 + 16), t136);
                                gm_b16_8 t138 = gm_f_format_mrlevsk_sso7d0d((void *)NULL, cx, NULL, &t137);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t139 = GM_LD(gm_b16_8, ((uint8_t *)&t138));
                                gm_l20 = t139;
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_b16_8 t140;
                            GM_ST(void *, (uint8_t *)&t140, (void *)(gm_sr4qbrk6tlgaa));
                            GM_ST(uintptr_t, (uint8_t *)&t140 + 8, (uintptr_t)(0));
                            gm_l20 = t140;
                        }
gm_lb16:;
                        {
                            void * t141 = gm_l0;
                            gm_tl874t2atnlh3 t142 = gm_l3;
                            void * t143 = gm_l0;
                            gm_t88rcucg1b7uk t144 = gm_l5;
                            gm_b16_8 t145 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t143, t144);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t146 = gm_l0;
                            gm_t88rcucg1b7uk t147 = gm_l1;
                            gm_b16_8 t148 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t146, t147);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t149 = gm_l20;
                            gm_tfeab279c16rr t150;
                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 0), t145);
                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 16), t148);
                            GM_ST(gm_b16_8, ((uint8_t *)&t150 + 32), t149);
                            gm_b16_8 t151 = gm_f_format_d0lfl1k_sso7d0d((void *)NULL, cx, NULL, &t150);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
                            gm_b0_1 t153 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t141, t142, t152);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t154 = gm_l0;
                        void * t155 = GM_LD(void *, (((uint8_t *)t154) + 384));
                        gm_tl874t2atnlh3 t156 = gm_l3;
                        void * t157 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t155, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l23 = t157;
                        goto gm_lb5;
                    }
gm_lb6:;
                    void * t158 = gm_l0;
                    gm_tl874t2atnlh3 t159 = gm_l3;
                    void * t160 = gm_l0;
                    gm_t88rcucg1b7uk t161 = gm_l5;
                    gm_b16_8 t162 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t163 = gm_l0;
                    gm_t88rcucg1b7uk t164 = gm_l1;
                    gm_b16_8 t165 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t163, t164);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t6j6smj7qoctu t166;
                    GM_ST(gm_b16_8, ((uint8_t *)&t166 + 0), t162);
                    GM_ST(gm_b16_8, ((uint8_t *)&t166 + 16), t165);
                    gm_b16_8 t167 = gm_f_format_9rhpk5t_sso7d0d((void *)NULL, cx, NULL, &t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&t167));
                    gm_b0_1 t169 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t158, t159, t168);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t170 = gm_l0;
                    void * t171 = GM_LD(void *, (((uint8_t *)t170) + 384));
                    gm_tl874t2atnlh3 t172 = gm_l3;
                    void * t173 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t171, t172);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t173;
                    goto gm_fret;
                    gm_l23 = ((void *)0);
                }
gm_lb5:;
                void * t174 = gm_l23;
                gm_l21 = t174;
                goto gm_lb3;
            }
gm_lb4:;
            void * t175 = gm_l0;
            gm_tl874t2atnlh3 t176 = gm_l3;
            void * t177 = gm_l0;
            gm_t88rcucg1b7uk t178 = gm_l5;
            gm_b16_8 t179 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t177, t178);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t180 = gm_l0;
            gm_t88rcucg1b7uk t181 = gm_l1;
            gm_b16_8 t182 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t180, t181);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t183;
            GM_ST(gm_b16_8, ((uint8_t *)&t183 + 0), t179);
            GM_ST(gm_b16_8, ((uint8_t *)&t183 + 16), t182);
            gm_b16_8 t184 = gm_f_format_9rhpk5t_sso7d0d((void *)NULL, cx, NULL, &t183);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&t184));
            gm_b0_1 t186 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t175, t176, t185);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t187 = gm_l0;
            void * t188 = GM_LD(void *, (((uint8_t *)t187) + 384));
            gm_tl874t2atnlh3 t189 = gm_l3;
            void * t190 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t188, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t190;
            goto gm_fret;
            gm_l21 = ((void *)0);
        }
gm_lb3:;
    }
    {
        void * t191 = gm_l21;
        F.ret = t191;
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
__attribute__((aligned(4))) void * gm_f_math_vector_method_ko2814s(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_math_vector_method_ko2814s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    uint64_t gm_l8; /* len */
    gm_t88rcucg1b7uk gm_l9; /* elem */
    void * gm_l11; /* x */
    gm_ts6oqppjh0ba3 gm_l12; /* mul */
    gm_ts6oqppjh0ba3 gm_l13; /* add */
    gm_ts6oqppjh0ba3 gm_l14; /* sub */
    void * gm_l15; /* y0 */
    void * gm_l16; /* y */
    void * gm_l17; /* tail */
    void * gm_l18; /* acc */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    void * gm_l22; /* p */
    void * gm_l23; /* a */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_t2lqu8jsj511d gm_l28; /* ij */
    uint64_t gm_l29; /* i */
    uint64_t gm_l30; /* j */
    void * gm_l31; /* p */
    void * gm_l32; /* q */
    gm_t15hmfia7l7vj gm_l33; /* op */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* i */
    gm_t5fru0lp11n7t gm_l38; /* <temporary array> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* i */
    gm_tn3r4rvlh0rsv gm_l43; /* <temporary array> */
    void * gm_l44; /* tail */
    void * gm_l45; /* acc */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint64_t gm_l48; /* i */
    void * gm_l49; /* e */
    void * gm_l50; /* p */
    void * gm_l51; /* a */
    void * gm_l52; /* total */
    gm_tn3r4rvlh0rsv gm_l53; /* <temporary array> */
    void * gm_l54; /* tail */
    gm_b16_8 gm_l55; /* hint */
    GM_STACK_CHECK(&F, 4765u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tb7u19loo3j87 gm_l56;
    void * gm_l57;
    void * gm_l58;
    uint8_t gm_l59;
    void * gm_l60;
    uint8_t gm_l61;
    {
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
        void * t45 = (void *)(((uint8_t *)t44) + 8);
        gm_l6 = t45;
        void * t46 = gm_l6;
        gm_t88rcucg1b7uk t47 = gm_l2;
        gm_f_math_vector_parts_49c7865((void *)&gm_l56, t46, GM_CONV(gm_csguankko4lmhd, t47));
        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l56))[16] != 0);
        if (t48) {
            gm_tlcm4lvu3g1a8 t49 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l56));
            gm_l7 = t49;
        } else {
            void * t50 = gm_l0;
            void * t51 = GM_LD(void *, (((uint8_t *)t50) + 384));
            gm_tl874t2atnlh3 t52 = gm_l5;
            void * t53 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t53;
            goto gm_fret;
        }
        uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l8 = t54;
        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_l9 = t55;
        gm_trqfvmjtt4sij t56;
        gm_f_list_ir0h3tc_2((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t56;
        void * t57 = gm_l0;
        void * t58 = gm_l1;
        void * t59 = (void *)((uint8_t *)&F.l10);
        void * t60 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t57, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t60;
        gm_t9qkh0rsooc8d t61;
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t62;
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62 + 1), t61);
        gm_l12 = t62;
        gm_t9qkh0rsooc8d t63;
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t64;
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 1), t63);
        gm_l13 = t64;
        gm_t9qkh0rsooc8d t65;
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 1), t65);
        gm_l14 = t66;
        {
            {
                {
                    {
                        {
                            {
                                gm_b16_8 t67 = gm_l3;
                                gm_b16_8 t68;
                                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sg1h22ve4uqmq));
                                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(3));
                                uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                if (!t69) {
                                    goto gm_lb4;
                                }
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                gm_b16_8 t70 = gm_l3;
                                gm_b16_8 t71;
                                GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sgvnpogt67see));
                                GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(5));
                                uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
                                if (!t72) {
                                    goto gm_lb5;
                                }
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                gm_b16_8 t73 = gm_l3;
                                gm_b16_8 t74;
                                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sm3o0uerjumpm));
                                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(3));
                                uint8_t t75 = (gm_eq0iqiubfm7e(((uint8_t *)&t73), ((uint8_t *)&t74)));
                                if (!t75) {
                                    goto gm_lb6;
                                }
                                goto gm_lb3;
                            }
gm_lb6:;
                            {
                                gm_b16_8 t76 = gm_l3;
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s2mtoab140jp6));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(3));
                                uint8_t t78 = (gm_eq0iqiubfm7e(((uint8_t *)&t76), ((uint8_t *)&t77)));
                                if (!t78) {
                                    goto gm_lb7;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                            goto gm_lb2;
                        }
gm_lb3:;
                        void * t79 = gm_l0;
                        gm_b16_8 t80 = gm_l4;
                        gm_b16_8 t81 = gm_l3;
                        gm_tl874t2atnlh3 t82 = gm_l5;
                        uint8_t t83 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t79, t80, ((uint64_t)1ULL), t81, t82);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t84 = (uint8_t)!t83;
                        if (t84) {
                            void * t85 = gm_l0;
                            void * t86 = GM_LD(void *, (((uint8_t *)t85) + 384));
                            gm_tl874t2atnlh3 t87 = gm_l5;
                            void * t88 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t86, t87);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t88;
                            goto gm_fret;
                        }
                        void * t89 = gm_l0;
                        gm_b16_8 t90 = gm_l4;
                        gm_t88rcucg1b7uk t91 = gm_l2;
                        gm_tl874t2atnlh3 t92 = gm_l5;
                        void * t93 = gm_f_value_arg_i5l23i1((void *)NULL, cx, NULL, t89, t90, ((uint64_t)0ULL), t91, t92);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t93;
                        void * t94 = gm_l0;
                        void * t95 = gm_l15;
                        void * t96 = (void *)((uint8_t *)&F.l10);
                        void * t97 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t94, t95, t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t97;
                        {
                            {
                                gm_b16_8 t98 = gm_l3;
                                gm_b16_8 t99;
                                GM_ST(void *, (uint8_t *)&t99, (void *)(gm_sgvnpogt67see));
                                GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                                uint8_t t100 = (gm_eq0iqiubfm7e(((uint8_t *)&t98), ((uint8_t *)&t99)));
                                if (!t100) {
                                    goto gm_lb9;
                                }
                                uint64_t t101 = gm_l8;
                                uint8_t t102 = (!(t101 == ((uint64_t)3ULL)));
                                if (!t102) {
                                    goto gm_lb9;
                                }
                                void * t103 = gm_l0;
                                gm_tl874t2atnlh3 t104 = gm_l5;
                                void * t105 = gm_l0;
                                gm_t88rcucg1b7uk t106 = gm_l2;
                                gm_b16_8 t107 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t105, t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t108 = gm_l8;
                                gm_t3877pk7lv748 t109;
                                GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t107);
                                GM_ST(uint64_t, ((uint8_t *)&t109 + 16), t108);
                                gm_b16_8 t110 = gm_f_format_c8fgv1v((void *)NULL, cx, NULL, &t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                gm_b0_1 t112 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t103, t104, t111);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t113 = gm_l0;
                                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 384));
                                gm_tl874t2atnlh3 t115 = gm_l5;
                                void * t116 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t114, t115);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t116;
                                goto gm_fret;
                            }
gm_lb9:;
                        }
gm_lb8:;
                    }
                    {
                        void * t117 = gm_l0;
                        void * t118 = GM_LD(void *, (((uint8_t *)t117) + 384));
                        gm_tl874t2atnlh3 t119 = gm_l5;
                        void * t120 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t120;
                        gm_b16_8 t121 = gm_l3;
                        gm_b16_8 t122;
                        GM_ST(void *, (uint8_t *)&t122, (void *)(gm_sg1h22ve4uqmq));
                        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(3));
                        uint8_t t123 = (gm_eq0iqiubfm7e(((uint8_t *)&t121), ((uint8_t *)&t122)));
                        if (t123) {
                            gm_l18 = ((void *)0);
                            gm_l20 = ((uint64_t)0ULL);
                            uint64_t t124 = gm_l8;
                            gm_l19 = t124;
                            {
                                for (;;) {
                                    uint64_t t125 = gm_l20;
                                    uint64_t t126 = gm_l19;
                                    uint8_t t127 = (t125 < t126);
                                    if (!t127) {
                                        goto gm_lb10;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t128 = gm_l20;
                                                gm_l21 = t128;
                                                void * t129 = gm_l0;
                                                gm_ts6oqppjh0ba3 t130 = gm_l12;
                                                void * t131 = gm_l0;
                                                void * t132 = gm_l11;
                                                gm_t88rcucg1b7uk t133 = gm_l9;
                                                uint64_t t134 = gm_l21;
                                                void * t135 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t131, t132, t133, t134);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t136 = gm_l0;
                                                void * t137 = gm_l16;
                                                gm_t88rcucg1b7uk t138 = gm_l9;
                                                uint64_t t139 = gm_l21;
                                                void * t140 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t136, t137, t138, t139);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t141 = gm_l5;
                                                void * t142 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t129, t130, t135, t140, t141);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l22 = t142;
                                                {
                                                    {
                                                        uint8_t t143 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
                                                        if (!t143) {
                                                            goto gm_lb16;
                                                        }
                                                        void * t144 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                        gm_l23 = t144;
                                                        void * t145 = gm_l0;
                                                        gm_ts6oqppjh0ba3 t146 = gm_l13;
                                                        void * t147 = gm_l23;
                                                        void * t148 = gm_l22;
                                                        gm_tl874t2atnlh3 t149 = gm_l5;
                                                        void * t150 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t145, t146, t147, t148, t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l57 = t150;
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                    void * t151 = gm_l22;
                                                    gm_l57 = t151;
                                                }
gm_lb15:;
                                                void * t152 = gm_l57;
                                                gm_l18 = t152;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 175, 17);
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    uint64_t t153 = gm_l20;
                                    uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
                                    gm_l20 = t154;
                                }
                            }
gm_lb10:;
                            uint8_t t155 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
                            if (t155) {
                                void * t156 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                gm_l58 = t156;
                            } else {
                                void * t157 = gm_l0;
                                void * t158 = GM_LD(void *, (((uint8_t *)t157) + 384));
                                gm_tl874t2atnlh3 t159 = gm_l5;
                                void * t160 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t158, t159);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t160;
                                goto gm_fret;
                            }
                            void * t161 = gm_l58;
                            gm_l17 = t161;
                        } else {
                            gm_b16_8 t162 = gm_l3;
                            gm_b16_8 t163;
                            GM_ST(void *, (uint8_t *)&t163, (void *)(gm_sgvnpogt67see));
                            GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(5));
                            uint8_t t164 = (gm_eq0iqiubfm7e(((uint8_t *)&t162), ((uint8_t *)&t163)));
                            if (t164) {
                                {
                                    gm_trqfvmjtt4sij t165;
                                    gm_f_list_vp1djv1_2((void *)&t165, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l24 = t165;
                                }
                                {
                                    gm_t2lqu8jsj511d t166;
                                    GM_ST(uint64_t, ((uint8_t *)&t166 + 0), ((uint64_t)1ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t166 + 8), ((uint64_t)2ULL));
                                    gm_t2lqu8jsj511d t167;
                                    GM_ST(uint64_t, ((uint8_t *)&t167 + 0), ((uint64_t)2ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t167 + 8), ((uint64_t)0ULL));
                                    gm_t2lqu8jsj511d t168;
                                    GM_ST(uint64_t, ((uint8_t *)&t168 + 0), ((uint64_t)0ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t168 + 8), ((uint64_t)1ULL));
                                    gm_t8o2b5qnbhu2s t169;
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t169 + 0), t166);
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t169 + 16), t167);
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t169 + 32), t168);
                                    F.l25 = t169;
                                }
                                void * t170 = (void *)((uint8_t *)&F.l25);
                                uint64_t t171 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t172;
                                GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t170 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
                                gm_l26 = t172;
                                gm_l27 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t173 = gm_l27;
                                        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint8_t t175 = (t173 < t174);
                                        if (!t175) {
                                            goto gm_lb17;
                                        }
                                        {
                                            void * t176 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                            uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                            uint64_t t178 = gm_l27;
                                            {
                                                {
                                                    gm_t2lqu8jsj511d t179 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t176) + (uintptr_t)t178 * 16));
                                                    gm_l28 = t179;
                                                    uint64_t t180 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                                    gm_l29 = t180;
                                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                    gm_l30 = t181;
                                                    void * t182 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t183 = gm_l12;
                                                    void * t184 = gm_l0;
                                                    void * t185 = gm_l11;
                                                    gm_t88rcucg1b7uk t186 = gm_l9;
                                                    uint64_t t187 = gm_l29;
                                                    void * t188 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t184, t185, t186, t187);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t189 = gm_l0;
                                                    void * t190 = gm_l16;
                                                    gm_t88rcucg1b7uk t191 = gm_l9;
                                                    uint64_t t192 = gm_l30;
                                                    void * t193 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t189, t190, t191, t192);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tl874t2atnlh3 t194 = gm_l5;
                                                    void * t195 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t182, t183, t188, t193, t194);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l31 = t195;
                                                    void * t196 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t197 = gm_l12;
                                                    void * t198 = gm_l0;
                                                    void * t199 = gm_l11;
                                                    gm_t88rcucg1b7uk t200 = gm_l9;
                                                    uint64_t t201 = gm_l30;
                                                    void * t202 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t198, t199, t200, t201);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t203 = gm_l0;
                                                    void * t204 = gm_l16;
                                                    gm_t88rcucg1b7uk t205 = gm_l9;
                                                    uint64_t t206 = gm_l29;
                                                    void * t207 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t203, t204, t205, t206);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tl874t2atnlh3 t208 = gm_l5;
                                                    void * t209 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t196, t197, t202, t207, t208);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l32 = t209;
                                                    void * t210 = (void *)((uint8_t *)&F.l24);
                                                    void * t211 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t212 = gm_l14;
                                                    void * t213 = gm_l31;
                                                    void * t214 = gm_l32;
                                                    gm_tl874t2atnlh3 t215 = gm_l5;
                                                    void * t216 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t211, t212, t213, t214, t215);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t217 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t210, &(*(gm_tu9od693vb52r *)((uint8_t *)t216)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb21:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 182, 17);
                                            }
gm_lb20:;
                                        }
gm_lb19:;
                                        uint64_t t218 = gm_l27;
                                        uint64_t t219 = (uint64_t)((uint64_t)t218 + (uint64_t)((uint64_t)1ULL));
                                        gm_l27 = t219;
                                    }
                                }
gm_lb17:;
                                {
                                    gm_t88rcucg1b7uk t220 = gm_l2;
                                    gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                    gm_tl874t2atnlh3 t222 = gm_l5;
                                    gm_t2utdmquh0c0o t223;
                                    memset(&t223, 0, sizeof t223);
                                    GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t223 + 8), t221);
                                    void * t224 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t220, &t223, t222);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t224;
                                }
                            } else {
                                gm_b16_8 t225 = gm_l3;
                                gm_b16_8 t226;
                                GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sm3o0uerjumpm));
                                GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(3));
                                uint8_t t227 = (gm_eq0iqiubfm7e(((uint8_t *)&t225), ((uint8_t *)&t226)));
                                if (t227) {
                                    gm_t15hmfia7l7vj t228;
                                    GM_ST(uint8_t, (uint8_t *)&t228 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t228 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t228 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t228 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)17ULL));
                                    gm_l33 = t228;
                                } else {
                                    gm_t15hmfia7l7vj t229;
                                    GM_ST(uint8_t, (uint8_t *)&t229 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t229 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t229 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t229 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)18ULL));
                                    gm_l33 = t229;
                                }
                                {
                                    gm_trqfvmjtt4sij t230;
                                    gm_f_list_vp1djv1_2((void *)&t230, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l34 = t230;
                                }
                                gm_l36 = ((uint64_t)0ULL);
                                uint64_t t231 = gm_l8;
                                gm_l35 = t231;
                                {
                                    for (;;) {
                                        uint64_t t232 = gm_l36;
                                        uint64_t t233 = gm_l35;
                                        uint8_t t234 = (t232 < t233);
                                        if (!t234) {
                                            goto gm_lb22;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t235 = gm_l36;
                                                    gm_l37 = t235;
                                                    void * t236 = (void *)((uint8_t *)&F.l34);
                                                    gm_t15hmfia7l7vj t237 = gm_l33;
                                                    gm_t88rcucg1b7uk t238 = gm_l9;
                                                    void * t239 = gm_l0;
                                                    void * t240 = gm_l11;
                                                    gm_t88rcucg1b7uk t241 = gm_l9;
                                                    uint64_t t242 = gm_l37;
                                                    void * t243 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t239, t240, t241, t242);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t244 = gm_l0;
                                                    void * t245 = gm_l16;
                                                    gm_t88rcucg1b7uk t246 = gm_l9;
                                                    uint64_t t247 = gm_l37;
                                                    void * t248 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t244, t245, t246, t247);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_t5fru0lp11n7t t249;
                                                    GM_ST(void *, ((uint8_t *)&t249 + 0), t243);
                                                    GM_ST(void *, ((uint8_t *)&t249 + 8), t248);
                                                    gm_l38 = t249;
                                                    void * t250 = (void *)((uint8_t *)&gm_l38);
                                                    uint64_t t251 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t252;
                                                    GM_ST(void *, (uint8_t *)&t252, (void *)(((uint8_t *)t250 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(t251));
                                                    gm_tl874t2atnlh3 t253 = gm_l5;
                                                    void * t254 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t237, t238, t252, t253);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t255 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t236, &(*(gm_tu9od693vb52r *)((uint8_t *)t254)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 193, 17);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t256 = gm_l36;
                                        uint64_t t257 = (uint64_t)((uint64_t)t256 + (uint64_t)((uint64_t)1ULL));
                                        gm_l36 = t257;
                                    }
                                }
gm_lb22:;
                                {
                                    gm_t88rcucg1b7uk t258 = gm_l2;
                                    gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                    gm_tl874t2atnlh3 t260 = gm_l5;
                                    gm_t2utdmquh0c0o t261;
                                    memset(&t261, 0, sizeof t261);
                                    GM_ST(uint8_t, ((uint8_t *)&t261 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t261 + 8), t259);
                                    void * t262 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t258, &t261, t260);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t262;
                                }
                            }
                        }
                    }
                    {
                        void * t263 = gm_l17;
                        gm_t88rcucg1b7uk t264 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t263));
                        gm_b16_8 t265 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                        void * t266 = gm_l17;
                        gm_tl874t2atnlh3 t267 = gm_l5;
                        void * t268 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t264, t265, t266, t267);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t268;
                        goto gm_fret;
                    }
                }
gm_lb2:;
            }
            {
                {
                    gm_b16_8 t269 = gm_l3;
                    gm_b16_8 t270;
                    GM_ST(void *, (uint8_t *)&t270, (void *)(gm_sbl3pbs9195ho));
                    GM_ST(uintptr_t, (uint8_t *)&t270 + 8, (uintptr_t)(3));
                    uint8_t t271 = (gm_eq0iqiubfm7e(((uint8_t *)&t269), ((uint8_t *)&t270)));
                    if (!t271) {
                        goto gm_lb27;
                    }
                    void * t272 = gm_l0;
                    gm_b16_8 t273 = gm_l4;
                    gm_b16_8 t274 = gm_l3;
                    gm_tl874t2atnlh3 t275 = gm_l5;
                    uint8_t t276 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t272, t273, ((uint64_t)0ULL), t274, t275);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t277 = (uint8_t)!t276;
                    if (t277) {
                        void * t278 = gm_l0;
                        void * t279 = GM_LD(void *, (((uint8_t *)t278) + 384));
                        gm_tl874t2atnlh3 t280 = gm_l5;
                        void * t281 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t279, t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t281;
                        goto gm_fret;
                    }
                    void * t282 = gm_l6;
                    gm_t88rcucg1b7uk t283 = gm_l9;
                    uint8_t t284 = gm_f_is_signed_integer_s66djm7(t282, GM_CONV(gm_csguankko4lmhd, t283));
                    if (t284) {
                        gm_l59 = ((uint8_t)1);
                    } else {
                        void * t285 = gm_l6;
                        gm_t88rcucg1b7uk t286 = gm_l9;
                        uint8_t t287 = gm_f_is_float_3jk89qu(t285, GM_CONV(gm_csguankko4lmhd, t286));
                        gm_l59 = t287;
                    }
                    uint8_t t288 = gm_l59;
                    uint8_t t289 = (uint8_t)!t288;
                    if (t289) {
                        void * t290 = gm_l0;
                        gm_tl874t2atnlh3 t291 = gm_l5;
                        void * t292 = gm_l0;
                        gm_t88rcucg1b7uk t293 = gm_l9;
                        gm_b16_8 t294 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t292, t293);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t295;
                        GM_ST(gm_b16_8, ((uint8_t *)&t295 + 0), t294);
                        gm_b16_8 t296 = gm_f_format_gmfdekn((void *)NULL, cx, NULL, t295);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&t296));
                        gm_b0_1 t298 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t290, t291, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t299 = gm_l0;
                        void * t300 = GM_LD(void *, (((uint8_t *)t299) + 384));
                        gm_tl874t2atnlh3 t301 = gm_l5;
                        void * t302 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t300, t301);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t302;
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t303;
                        gm_f_list_vp1djv1_2((void *)&t303, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l39 = t303;
                    }
                    gm_l41 = ((uint64_t)0ULL);
                    uint64_t t304 = gm_l8;
                    gm_l40 = t304;
                    {
                        for (;;) {
                            uint64_t t305 = gm_l41;
                            uint64_t t306 = gm_l40;
                            uint8_t t307 = (t305 < t306);
                            if (!t307) {
                                goto gm_lb28;
                            }
                            {
                                {
                                    {
                                        uint64_t t308 = gm_l41;
                                        gm_l42 = t308;
                                        void * t309 = (void *)((uint8_t *)&F.l39);
                                        gm_t88rcucg1b7uk t310 = gm_l9;
                                        void * t311 = gm_l0;
                                        void * t312 = gm_l11;
                                        gm_t88rcucg1b7uk t313 = gm_l9;
                                        uint64_t t314 = gm_l42;
                                        gm_t15hmfia7l7vj t315;
                                        GM_ST(uint8_t, (uint8_t *)&t315 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t315 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t315 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t315 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t315 + 0), ((uint8_t)20ULL));
                                        void * t316 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t311, t312, t313, t314);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tn3r4rvlh0rsv t317;
                                        GM_ST(void *, ((uint8_t *)&t317 + 0), t316);
                                        gm_l43 = t317;
                                        void * t318 = (void *)((uint8_t *)&gm_l43);
                                        uint64_t t319 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t320;
                                        GM_ST(void *, (uint8_t *)&t320, (void *)(((uint8_t *)t318 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                        GM_ST(uintptr_t, (uint8_t *)&t320 + 8, (uintptr_t)(t319));
                                        gm_tl874t2atnlh3 t321 = gm_l5;
                                        void * t322 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t315, t310, t320, t321);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t323 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t309, &(*(gm_tu9od693vb52r *)((uint8_t *)t322)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb31;
                                    }
gm_lb32:;
                                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 205, 13);
                                }
gm_lb31:;
                            }
gm_lb30:;
                            uint64_t t324 = gm_l41;
                            uint64_t t325 = (uint64_t)((uint64_t)t324 + (uint64_t)((uint64_t)1ULL));
                            gm_l41 = t325;
                        }
                    }
gm_lb28:;
                    {
                        gm_t88rcucg1b7uk t326 = gm_l2;
                        gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                        gm_tl874t2atnlh3 t328 = gm_l5;
                        gm_t2utdmquh0c0o t329;
                        memset(&t329, 0, sizeof t329);
                        GM_ST(uint8_t, ((uint8_t *)&t329 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t329 + 8), t327);
                        void * t330 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t326, &t329, t328);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l44 = t330;
                    }
                    gm_t88rcucg1b7uk t331 = gm_l2;
                    gm_b16_8 t332 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    void * t333 = gm_l44;
                    gm_tl874t2atnlh3 t334 = gm_l5;
                    void * t335 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t331, t332, t333, t334);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t335;
                    goto gm_fret;
                }
gm_lb27:;
            }
            {
                {
                    gm_b16_8 t336 = gm_l3;
                    gm_b16_8 t337;
                    GM_ST(void *, (uint8_t *)&t337, (void *)(gm_s6fdn1h3c830p));
                    GM_ST(uintptr_t, (uint8_t *)&t337 + 8, (uintptr_t)(4));
                    uint8_t t338 = (gm_eq0iqiubfm7e(((uint8_t *)&t336), ((uint8_t *)&t337)));
                    if (!t338) {
                        goto gm_lb33;
                    }
                    void * t339 = gm_l0;
                    gm_b16_8 t340 = gm_l4;
                    gm_b16_8 t341 = gm_l3;
                    gm_tl874t2atnlh3 t342 = gm_l5;
                    uint8_t t343 = gm_f_arity_vmamjfj((void *)NULL, cx, NULL, t339, t340, ((uint64_t)0ULL), t341, t342);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t344 = (uint8_t)!t343;
                    if (t344) {
                        void * t345 = gm_l0;
                        void * t346 = GM_LD(void *, (((uint8_t *)t345) + 384));
                        gm_tl874t2atnlh3 t347 = gm_l5;
                        void * t348 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t346, t347);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t348;
                        goto gm_fret;
                    }
                    void * t349 = gm_l6;
                    gm_t88rcucg1b7uk t350 = gm_l9;
                    uint8_t t351 = gm_f_is_float_3jk89qu(t349, GM_CONV(gm_csguankko4lmhd, t350));
                    uint8_t t352 = (uint8_t)!t351;
                    if (t352) {
                        void * t353 = gm_l0;
                        gm_tl874t2atnlh3 t354 = gm_l5;
                        void * t355 = gm_l0;
                        gm_t88rcucg1b7uk t356 = gm_l9;
                        gm_b16_8 t357 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t355, t356);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t358;
                        GM_ST(gm_b16_8, ((uint8_t *)&t358 + 0), t357);
                        gm_b16_8 t359 = gm_f_format_mcgdakk((void *)NULL, cx, NULL, t358);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t360 = GM_LD(gm_b16_8, ((uint8_t *)&t359));
                        gm_b0_1 t361 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t353, t354, t360);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t362 = gm_l0;
                        void * t363 = GM_LD(void *, (((uint8_t *)t362) + 384));
                        gm_tl874t2atnlh3 t364 = gm_l5;
                        void * t365 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t363, t364);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t365;
                        goto gm_fret;
                    }
                    gm_l45 = ((void *)0);
                    gm_l47 = ((uint64_t)0ULL);
                    uint64_t t366 = gm_l8;
                    gm_l46 = t366;
                    {
                        for (;;) {
                            uint64_t t367 = gm_l47;
                            uint64_t t368 = gm_l46;
                            uint8_t t369 = (t367 < t368);
                            if (!t369) {
                                goto gm_lb34;
                            }
                            {
                                {
                                    {
                                        uint64_t t370 = gm_l47;
                                        gm_l48 = t370;
                                        void * t371 = gm_l0;
                                        void * t372 = gm_l11;
                                        gm_t88rcucg1b7uk t373 = gm_l9;
                                        uint64_t t374 = gm_l48;
                                        void * t375 = gm_f_math_elem_iuerhch((void *)NULL, cx, NULL, t371, t372, t373, t374);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l49 = t375;
                                        void * t376 = gm_l0;
                                        gm_ts6oqppjh0ba3 t377 = gm_l12;
                                        void * t378 = gm_l49;
                                        void * t379 = gm_l49;
                                        gm_tl874t2atnlh3 t380 = gm_l5;
                                        void * t381 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t376, t377, t378, t379, t380);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l50 = t381;
                                        {
                                            {
                                                uint8_t t382 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l45)) != 0);
                                                if (!t382) {
                                                    goto gm_lb40;
                                                }
                                                void * t383 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                gm_l51 = t383;
                                                void * t384 = gm_l0;
                                                gm_ts6oqppjh0ba3 t385 = gm_l13;
                                                void * t386 = gm_l51;
                                                void * t387 = gm_l50;
                                                gm_tl874t2atnlh3 t388 = gm_l5;
                                                void * t389 = gm_f_arith_op_hsstk43((void *)NULL, cx, NULL, t384, t385, t386, t387, t388);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l60 = t389;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            void * t390 = gm_l50;
                                            gm_l60 = t390;
                                        }
gm_lb39:;
                                        void * t391 = gm_l60;
                                        gm_l45 = t391;
                                        goto gm_lb37;
                                    }
gm_lb38:;
                                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 216, 13);
                                }
gm_lb37:;
                            }
gm_lb36:;
                            uint64_t t392 = gm_l47;
                            uint64_t t393 = (uint64_t)((uint64_t)t392 + (uint64_t)((uint64_t)1ULL));
                            gm_l47 = t393;
                        }
                    }
gm_lb34:;
                    uint8_t t394 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l45)) != 0);
                    if (t394) {
                        void * t395 = GM_LD(void *, ((uint8_t *)&gm_l45));
                        gm_l52 = t395;
                    } else {
                        void * t396 = gm_l0;
                        void * t397 = GM_LD(void *, (((uint8_t *)t396) + 384));
                        gm_tl874t2atnlh3 t398 = gm_l5;
                        void * t399 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t397, t398);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t399;
                        goto gm_fret;
                    }
                    gm_t88rcucg1b7uk t400 = gm_l9;
                    void * t401 = gm_l52;
                    gm_tn3r4rvlh0rsv t402;
                    GM_ST(void *, ((uint8_t *)&t402 + 0), t401);
                    gm_t15hmfia7l7vj t403;
                    GM_ST(uint8_t, (uint8_t *)&t403 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t403 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t403 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t403 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t403 + 0), ((uint8_t)27ULL));
                    gm_l53 = t402;
                    void * t404 = (void *)((uint8_t *)&gm_l53);
                    uint64_t t405 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t406;
                    GM_ST(void *, (uint8_t *)&t406, (void *)(((uint8_t *)t404 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t406 + 8, (uintptr_t)(t405));
                    gm_tl874t2atnlh3 t407 = gm_l5;
                    void * t408 = gm_f_builtin_a7cjd7d((void *)NULL, cx, NULL, t403, t400, t406, t407);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l54 = t408;
                    void * t409 = gm_l54;
                    gm_t88rcucg1b7uk t410 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t409));
                    gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    void * t412 = gm_l54;
                    gm_tl874t2atnlh3 t413 = gm_l5;
                    void * t414 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t410, t411, t412, t413);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t414;
                    goto gm_fret;
                }
gm_lb33:;
            }
            {
                {
                    goto gm_lb1;
                }
gm_lb41:;
                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 163, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t415 = gm_l3;
        gm_thktgfdqiu183 t416 = GM_LD(gm_thktgfdqiu183, ((uint8_t *)gm_c1erfstgsme));
        uint8_t t417 = 0;
        for (uintptr_t i = 0; i < (uintptr_t)(28); i++) if (gm_eq0iqiubfm7e(((uint8_t *)&t416) + i * 16, ((uint8_t *)&t415))) { t417 = 1; break; }
        uint8_t t418 = (uint8_t)(t417);
        if (t418) {
            gm_l61 = ((uint8_t)1);
        } else {
            gm_b16_8 t419 = gm_l3;
            gm_b16_8 t420;
            GM_ST(void *, (uint8_t *)&t420, (void *)(gm_sbb1ri5er9djq));
            GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(3));
            gm_b16_8 t421;
            GM_ST(void *, (uint8_t *)&t421, (void *)(gm_snivf25e5fme8));
            GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(5));
            gm_b16_8 t422;
            GM_ST(void *, (uint8_t *)&t422, (void *)(gm_s4pmpk07ugvq6));
            GM_ST(uintptr_t, (uint8_t *)&t422 + 8, (uintptr_t)(4));
            gm_tfeab279c16rr t423;
            GM_ST(gm_b16_8, ((uint8_t *)&t423 + 0), t420);
            GM_ST(gm_b16_8, ((uint8_t *)&t423 + 16), t421);
            GM_ST(gm_b16_8, ((uint8_t *)&t423 + 32), t422);
            uint8_t t424 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t423) + 0, ((uint8_t *)&t419))) t424 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t423) + 16, ((uint8_t *)&t419))) t424 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t423) + 32, ((uint8_t *)&t419))) t424 = 1;
            uint8_t t425 = (uint8_t)(t424);
            gm_l61 = t425;
        }
        uint8_t t426 = gm_l61;
        if (t426) {
            gm_b16_8 t427 = gm_l3;
            gm_tnpifv20irnph t428;
            GM_ST(gm_b16_8, ((uint8_t *)&t428 + 0), t427);
            gm_b16_8 t429 = gm_f_format_86pfrlj((void *)NULL, cx, NULL, t428);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t430 = GM_LD(gm_b16_8, ((uint8_t *)&t429));
            gm_l55 = t430;
        } else {
            gm_b16_8 t431;
            GM_ST(void *, (uint8_t *)&t431, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t431 + 8, (uintptr_t)(0));
            gm_l55 = t431;
        }
        void * t432 = gm_l0;
        gm_tl874t2atnlh3 t433 = gm_l5;
        gm_b16_8 t434 = gm_l3;
        gm_b16_8 t435 = gm_l55;
        gm_t6j6smj7qoctu t436;
        GM_ST(gm_b16_8, ((uint8_t *)&t436 + 0), t434);
        GM_ST(gm_b16_8, ((uint8_t *)&t436 + 16), t435);
        gm_b16_8 t437 = gm_f_format_iepqo20((void *)NULL, cx, NULL, &t436);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t438 = GM_LD(gm_b16_8, ((uint8_t *)&t437));
        gm_b0_1 t439 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t432, t433, t438);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t440 = gm_l0;
        void * t441 = GM_LD(void *, (((uint8_t *)t440) + 384));
        gm_tl874t2atnlh3 t442 = gm_l5;
        void * t443 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t441, t442);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t443;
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
__attribute__((aligned(4))) void * gm_f_math_vector_method_ko2814s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_math_vector_method_ko2814s F;
    void * gm_l0; /* cx */
    void * gm_l1; /* recv */
    gm_t88rcucg1b7uk gm_l2; /* vt */
    gm_b16_8 gm_l3; /* n */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* tys */
    gm_tlcm4lvu3g1a8 gm_l7; /* parts */
    uint64_t gm_l8; /* len */
    gm_t88rcucg1b7uk gm_l9; /* elem */
    void * gm_l11; /* x */
    gm_ts6oqppjh0ba3 gm_l12; /* mul */
    gm_ts6oqppjh0ba3 gm_l13; /* add */
    gm_ts6oqppjh0ba3 gm_l14; /* sub */
    void * gm_l15; /* y0 */
    void * gm_l16; /* y */
    void * gm_l17; /* tail */
    void * gm_l18; /* acc */
    uint64_t gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    uint64_t gm_l21; /* i */
    void * gm_l22; /* p */
    void * gm_l23; /* a */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_t2lqu8jsj511d gm_l28; /* ij */
    uint64_t gm_l29; /* i */
    uint64_t gm_l30; /* j */
    void * gm_l31; /* p */
    void * gm_l32; /* q */
    gm_t15hmfia7l7vj gm_l33; /* op */
    uint64_t gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l37; /* i */
    gm_t5fru0lp11n7t gm_l38; /* <temporary array> */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* i */
    gm_tn3r4rvlh0rsv gm_l43; /* <temporary array> */
    void * gm_l44; /* tail */
    void * gm_l45; /* acc */
    uint64_t gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    uint64_t gm_l48; /* i */
    void * gm_l49; /* e */
    void * gm_l50; /* p */
    void * gm_l51; /* a */
    void * gm_l52; /* total */
    gm_tn3r4rvlh0rsv gm_l53; /* <temporary array> */
    void * gm_l54; /* tail */
    gm_b16_8 gm_l55; /* hint */
    GM_STACK_CHECK(&F, 4765u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tb7u19loo3j87 gm_l56;
    void * gm_l57;
    void * gm_l58;
    uint8_t gm_l59;
    void * gm_l60;
    uint8_t gm_l61;
    {
        void * t43 = gm_l0;
        void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
        void * t45 = (void *)(((uint8_t *)t44) + 8);
        gm_l6 = t45;
        void * t46 = gm_l6;
        gm_t88rcucg1b7uk t47 = gm_l2;
        gm_f_math_vector_parts_49c7865((void *)&gm_l56, t46, GM_CONV(gm_csguankko4lmhd, t47));
        uint8_t t48 = (uint8_t)((((uint8_t *)&gm_l56))[16] != 0);
        if (t48) {
            gm_tlcm4lvu3g1a8 t49 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l56));
            gm_l7 = t49;
        } else {
            void * t50 = gm_l0;
            void * t51 = GM_LD(void *, (((uint8_t *)t50) + 384));
            gm_tl874t2atnlh3 t52 = gm_l5;
            void * t53 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t51, t52);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t53;
            goto gm_fret;
        }
        uint64_t t54 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l8 = t54;
        gm_t88rcucg1b7uk t55 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
        gm_l9 = t55;
        gm_trqfvmjtt4sij t56;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t56, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t56;
        void * t57 = gm_l0;
        void * t58 = gm_l1;
        void * t59 = (void *)((uint8_t *)&F.l10);
        void * t60 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t57, t58, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l11 = t60;
        gm_t9qkh0rsooc8d t61;
        GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t62;
        GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)2ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t62 + 1), t61);
        gm_l12 = t62;
        gm_t9qkh0rsooc8d t63;
        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t64;
        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t64 + 1), t63);
        gm_l13 = t64;
        gm_t9qkh0rsooc8d t65;
        GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)0ULL));
        gm_ts6oqppjh0ba3 t66;
        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t66 + 1), t65);
        gm_l14 = t66;
        {
            {
                {
                    {
                        {
                            {
                                gm_b16_8 t67 = gm_l3;
                                gm_b16_8 t68;
                                GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sg1h22ve4uqmq));
                                GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(3));
                                uint8_t t69 = (gm_eq0iqiubfm7e(((uint8_t *)&t67), ((uint8_t *)&t68)));
                                if (!t69) {
                                    goto gm_lb4;
                                }
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                gm_b16_8 t70 = gm_l3;
                                gm_b16_8 t71;
                                GM_ST(void *, (uint8_t *)&t71, (void *)(gm_sgvnpogt67see));
                                GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(5));
                                uint8_t t72 = (gm_eq0iqiubfm7e(((uint8_t *)&t70), ((uint8_t *)&t71)));
                                if (!t72) {
                                    goto gm_lb5;
                                }
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                gm_b16_8 t73 = gm_l3;
                                gm_b16_8 t74;
                                GM_ST(void *, (uint8_t *)&t74, (void *)(gm_sm3o0uerjumpm));
                                GM_ST(uintptr_t, (uint8_t *)&t74 + 8, (uintptr_t)(3));
                                uint8_t t75 = (gm_eq0iqiubfm7e(((uint8_t *)&t73), ((uint8_t *)&t74)));
                                if (!t75) {
                                    goto gm_lb6;
                                }
                                goto gm_lb3;
                            }
gm_lb6:;
                            {
                                gm_b16_8 t76 = gm_l3;
                                gm_b16_8 t77;
                                GM_ST(void *, (uint8_t *)&t77, (void *)(gm_s2mtoab140jp6));
                                GM_ST(uintptr_t, (uint8_t *)&t77 + 8, (uintptr_t)(3));
                                uint8_t t78 = (gm_eq0iqiubfm7e(((uint8_t *)&t76), ((uint8_t *)&t77)));
                                if (!t78) {
                                    goto gm_lb7;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                            goto gm_lb2;
                        }
gm_lb3:;
                        void * t79 = gm_l0;
                        gm_b16_8 t80 = gm_l4;
                        gm_b16_8 t81 = gm_l3;
                        gm_tl874t2atnlh3 t82 = gm_l5;
                        uint8_t t83 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t79, t80, ((uint64_t)1ULL), t81, t82);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t84 = (uint8_t)!t83;
                        if (t84) {
                            void * t85 = gm_l0;
                            void * t86 = GM_LD(void *, (((uint8_t *)t85) + 384));
                            gm_tl874t2atnlh3 t87 = gm_l5;
                            void * t88 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t86, t87);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t88;
                            goto gm_fret;
                        }
                        void * t89 = gm_l0;
                        gm_b16_8 t90 = gm_l4;
                        gm_t88rcucg1b7uk t91 = gm_l2;
                        gm_tl874t2atnlh3 t92 = gm_l5;
                        void * t93 = gm_f_value_arg_i5l23i1_sso7d0d((void *)NULL, cx, NULL, t89, t90, ((uint64_t)0ULL), t91, t92);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t93;
                        void * t94 = gm_l0;
                        void * t95 = gm_l15;
                        void * t96 = (void *)((uint8_t *)&F.l10);
                        void * t97 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t94, t95, t96);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l16 = t97;
                        {
                            {
                                gm_b16_8 t98 = gm_l3;
                                gm_b16_8 t99;
                                GM_ST(void *, (uint8_t *)&t99, (void *)(gm_sgvnpogt67see));
                                GM_ST(uintptr_t, (uint8_t *)&t99 + 8, (uintptr_t)(5));
                                uint8_t t100 = (gm_eq0iqiubfm7e(((uint8_t *)&t98), ((uint8_t *)&t99)));
                                if (!t100) {
                                    goto gm_lb9;
                                }
                                uint64_t t101 = gm_l8;
                                uint8_t t102 = (!(t101 == ((uint64_t)3ULL)));
                                if (!t102) {
                                    goto gm_lb9;
                                }
                                void * t103 = gm_l0;
                                gm_tl874t2atnlh3 t104 = gm_l5;
                                void * t105 = gm_l0;
                                gm_t88rcucg1b7uk t106 = gm_l2;
                                gm_b16_8 t107 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t105, t106);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint64_t t108 = gm_l8;
                                gm_t3877pk7lv748 t109;
                                GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t107);
                                GM_ST(uint64_t, ((uint8_t *)&t109 + 16), t108);
                                gm_b16_8 t110 = gm_f_format_c8fgv1v_sso7d0d((void *)NULL, cx, NULL, &t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                gm_b0_1 t112 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t103, t104, t111);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t113 = gm_l0;
                                void * t114 = GM_LD(void *, (((uint8_t *)t113) + 384));
                                gm_tl874t2atnlh3 t115 = gm_l5;
                                void * t116 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t114, t115);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t116;
                                goto gm_fret;
                            }
gm_lb9:;
                        }
gm_lb8:;
                    }
                    {
                        void * t117 = gm_l0;
                        void * t118 = GM_LD(void *, (((uint8_t *)t117) + 384));
                        gm_tl874t2atnlh3 t119 = gm_l5;
                        void * t120 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t118, t119);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l17 = t120;
                        gm_b16_8 t121 = gm_l3;
                        gm_b16_8 t122;
                        GM_ST(void *, (uint8_t *)&t122, (void *)(gm_sg1h22ve4uqmq));
                        GM_ST(uintptr_t, (uint8_t *)&t122 + 8, (uintptr_t)(3));
                        uint8_t t123 = (gm_eq0iqiubfm7e(((uint8_t *)&t121), ((uint8_t *)&t122)));
                        if (t123) {
                            gm_l18 = ((void *)0);
                            gm_l20 = ((uint64_t)0ULL);
                            uint64_t t124 = gm_l8;
                            gm_l19 = t124;
                            {
                                for (;;) {
                                    uint64_t t125 = gm_l20;
                                    uint64_t t126 = gm_l19;
                                    uint8_t t127 = (t125 < t126);
                                    if (!t127) {
                                        goto gm_lb10;
                                    }
                                    {
                                        {
                                            {
                                                uint64_t t128 = gm_l20;
                                                gm_l21 = t128;
                                                void * t129 = gm_l0;
                                                gm_ts6oqppjh0ba3 t130 = gm_l12;
                                                void * t131 = gm_l0;
                                                void * t132 = gm_l11;
                                                gm_t88rcucg1b7uk t133 = gm_l9;
                                                uint64_t t134 = gm_l21;
                                                void * t135 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t131, t132, t133, t134);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                void * t136 = gm_l0;
                                                void * t137 = gm_l16;
                                                gm_t88rcucg1b7uk t138 = gm_l9;
                                                uint64_t t139 = gm_l21;
                                                void * t140 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t136, t137, t138, t139);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t141 = gm_l5;
                                                void * t142 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t129, t130, t135, t140, t141);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l22 = t142;
                                                {
                                                    {
                                                        uint8_t t143 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
                                                        if (!t143) {
                                                            goto gm_lb16;
                                                        }
                                                        void * t144 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                                        gm_l23 = t144;
                                                        void * t145 = gm_l0;
                                                        gm_ts6oqppjh0ba3 t146 = gm_l13;
                                                        void * t147 = gm_l23;
                                                        void * t148 = gm_l22;
                                                        gm_tl874t2atnlh3 t149 = gm_l5;
                                                        void * t150 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t145, t146, t147, t148, t149);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l57 = t150;
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                    void * t151 = gm_l22;
                                                    gm_l57 = t151;
                                                }
gm_lb15:;
                                                void * t152 = gm_l57;
                                                gm_l18 = t152;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 175, 17);
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    uint64_t t153 = gm_l20;
                                    uint64_t t154 = (uint64_t)((uint64_t)t153 + (uint64_t)((uint64_t)1ULL));
                                    gm_l20 = t154;
                                }
                            }
gm_lb10:;
                            uint8_t t155 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
                            if (t155) {
                                void * t156 = GM_LD(void *, ((uint8_t *)&gm_l18));
                                gm_l58 = t156;
                            } else {
                                void * t157 = gm_l0;
                                void * t158 = GM_LD(void *, (((uint8_t *)t157) + 384));
                                gm_tl874t2atnlh3 t159 = gm_l5;
                                void * t160 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t158, t159);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t160;
                                goto gm_fret;
                            }
                            void * t161 = gm_l58;
                            gm_l17 = t161;
                        } else {
                            gm_b16_8 t162 = gm_l3;
                            gm_b16_8 t163;
                            GM_ST(void *, (uint8_t *)&t163, (void *)(gm_sgvnpogt67see));
                            GM_ST(uintptr_t, (uint8_t *)&t163 + 8, (uintptr_t)(5));
                            uint8_t t164 = (gm_eq0iqiubfm7e(((uint8_t *)&t162), ((uint8_t *)&t163)));
                            if (t164) {
                                {
                                    gm_trqfvmjtt4sij t165;
                                    gm_f_list_vp1djv1_2_sso7d0d((void *)&t165, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l24 = t165;
                                }
                                {
                                    gm_t2lqu8jsj511d t166;
                                    GM_ST(uint64_t, ((uint8_t *)&t166 + 0), ((uint64_t)1ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t166 + 8), ((uint64_t)2ULL));
                                    gm_t2lqu8jsj511d t167;
                                    GM_ST(uint64_t, ((uint8_t *)&t167 + 0), ((uint64_t)2ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t167 + 8), ((uint64_t)0ULL));
                                    gm_t2lqu8jsj511d t168;
                                    GM_ST(uint64_t, ((uint8_t *)&t168 + 0), ((uint64_t)0ULL));
                                    GM_ST(uint64_t, ((uint8_t *)&t168 + 8), ((uint64_t)1ULL));
                                    gm_t8o2b5qnbhu2s t169;
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t169 + 0), t166);
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t169 + 16), t167);
                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t169 + 32), t168);
                                    F.l25 = t169;
                                }
                                void * t170 = (void *)((uint8_t *)&F.l25);
                                uint64_t t171 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t172;
                                GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t170 + (uintptr_t)((uint64_t)0ULL) * 16)));
                                GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
                                gm_l26 = t172;
                                gm_l27 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t173 = gm_l27;
                                        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                        uint8_t t175 = (t173 < t174);
                                        if (!t175) {
                                            goto gm_lb17;
                                        }
                                        {
                                            void * t176 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                            uint64_t t177 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                            uint64_t t178 = gm_l27;
                                            {
                                                {
                                                    gm_t2lqu8jsj511d t179 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)t176) + (uintptr_t)t178 * 16));
                                                    gm_l28 = t179;
                                                    uint64_t t180 = GM_LD(uint64_t, ((uint8_t *)&gm_l28));
                                                    gm_l29 = t180;
                                                    uint64_t t181 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                                    gm_l30 = t181;
                                                    void * t182 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t183 = gm_l12;
                                                    void * t184 = gm_l0;
                                                    void * t185 = gm_l11;
                                                    gm_t88rcucg1b7uk t186 = gm_l9;
                                                    uint64_t t187 = gm_l29;
                                                    void * t188 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t184, t185, t186, t187);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t189 = gm_l0;
                                                    void * t190 = gm_l16;
                                                    gm_t88rcucg1b7uk t191 = gm_l9;
                                                    uint64_t t192 = gm_l30;
                                                    void * t193 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t189, t190, t191, t192);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tl874t2atnlh3 t194 = gm_l5;
                                                    void * t195 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t182, t183, t188, t193, t194);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l31 = t195;
                                                    void * t196 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t197 = gm_l12;
                                                    void * t198 = gm_l0;
                                                    void * t199 = gm_l11;
                                                    gm_t88rcucg1b7uk t200 = gm_l9;
                                                    uint64_t t201 = gm_l30;
                                                    void * t202 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t198, t199, t200, t201);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t203 = gm_l0;
                                                    void * t204 = gm_l16;
                                                    gm_t88rcucg1b7uk t205 = gm_l9;
                                                    uint64_t t206 = gm_l29;
                                                    void * t207 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t203, t204, t205, t206);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tl874t2atnlh3 t208 = gm_l5;
                                                    void * t209 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t196, t197, t202, t207, t208);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l32 = t209;
                                                    void * t210 = (void *)((uint8_t *)&F.l24);
                                                    void * t211 = gm_l0;
                                                    gm_ts6oqppjh0ba3 t212 = gm_l14;
                                                    void * t213 = gm_l31;
                                                    void * t214 = gm_l32;
                                                    gm_tl874t2atnlh3 t215 = gm_l5;
                                                    void * t216 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t211, t212, t213, t214, t215);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t217 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t210, &(*(gm_tu9od693vb52r *)((uint8_t *)t216)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb20;
                                                }
gm_lb21:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 182, 17);
                                            }
gm_lb20:;
                                        }
gm_lb19:;
                                        uint64_t t218 = gm_l27;
                                        uint64_t t219 = (uint64_t)((uint64_t)t218 + (uint64_t)((uint64_t)1ULL));
                                        gm_l27 = t219;
                                    }
                                }
gm_lb17:;
                                {
                                    gm_t88rcucg1b7uk t220 = gm_l2;
                                    gm_b16_8 t221 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                    gm_tl874t2atnlh3 t222 = gm_l5;
                                    gm_t2utdmquh0c0o t223;
                                    memset(&t223, 0, sizeof t223);
                                    GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t223 + 8), t221);
                                    void * t224 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t220, &t223, t222);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t224;
                                }
                            } else {
                                gm_b16_8 t225 = gm_l3;
                                gm_b16_8 t226;
                                GM_ST(void *, (uint8_t *)&t226, (void *)(gm_sm3o0uerjumpm));
                                GM_ST(uintptr_t, (uint8_t *)&t226 + 8, (uintptr_t)(3));
                                uint8_t t227 = (gm_eq0iqiubfm7e(((uint8_t *)&t225), ((uint8_t *)&t226)));
                                if (t227) {
                                    gm_t15hmfia7l7vj t228;
                                    GM_ST(uint8_t, (uint8_t *)&t228 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t228 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t228 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t228 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t228 + 0), ((uint8_t)17ULL));
                                    gm_l33 = t228;
                                } else {
                                    gm_t15hmfia7l7vj t229;
                                    GM_ST(uint8_t, (uint8_t *)&t229 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t229 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t229 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t229 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t229 + 0), ((uint8_t)18ULL));
                                    gm_l33 = t229;
                                }
                                {
                                    gm_trqfvmjtt4sij t230;
                                    gm_f_list_vp1djv1_2_sso7d0d((void *)&t230, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l34 = t230;
                                }
                                gm_l36 = ((uint64_t)0ULL);
                                uint64_t t231 = gm_l8;
                                gm_l35 = t231;
                                {
                                    for (;;) {
                                        uint64_t t232 = gm_l36;
                                        uint64_t t233 = gm_l35;
                                        uint8_t t234 = (t232 < t233);
                                        if (!t234) {
                                            goto gm_lb22;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t235 = gm_l36;
                                                    gm_l37 = t235;
                                                    void * t236 = (void *)((uint8_t *)&F.l34);
                                                    gm_t15hmfia7l7vj t237 = gm_l33;
                                                    gm_t88rcucg1b7uk t238 = gm_l9;
                                                    void * t239 = gm_l0;
                                                    void * t240 = gm_l11;
                                                    gm_t88rcucg1b7uk t241 = gm_l9;
                                                    uint64_t t242 = gm_l37;
                                                    void * t243 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t239, t240, t241, t242);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    void * t244 = gm_l0;
                                                    void * t245 = gm_l16;
                                                    gm_t88rcucg1b7uk t246 = gm_l9;
                                                    uint64_t t247 = gm_l37;
                                                    void * t248 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t244, t245, t246, t247);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_t5fru0lp11n7t t249;
                                                    GM_ST(void *, ((uint8_t *)&t249 + 0), t243);
                                                    GM_ST(void *, ((uint8_t *)&t249 + 8), t248);
                                                    gm_l38 = t249;
                                                    void * t250 = (void *)((uint8_t *)&gm_l38);
                                                    uint64_t t251 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                                                    gm_b16_8 t252;
                                                    GM_ST(void *, (uint8_t *)&t252, (void *)(((uint8_t *)t250 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t252 + 8, (uintptr_t)(t251));
                                                    gm_tl874t2atnlh3 t253 = gm_l5;
                                                    void * t254 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t237, t238, t252, t253);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t255 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t236, &(*(gm_tu9od693vb52r *)((uint8_t *)t254)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb25;
                                                }
gm_lb26:;
                                                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 193, 17);
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        uint64_t t256 = gm_l36;
                                        uint64_t t257 = (uint64_t)((uint64_t)t256 + (uint64_t)((uint64_t)1ULL));
                                        gm_l36 = t257;
                                    }
                                }
gm_lb22:;
                                {
                                    gm_t88rcucg1b7uk t258 = gm_l2;
                                    gm_b16_8 t259 = GM_LD(gm_b16_8, ((uint8_t *)&F.l34));
                                    gm_tl874t2atnlh3 t260 = gm_l5;
                                    gm_t2utdmquh0c0o t261;
                                    memset(&t261, 0, sizeof t261);
                                    GM_ST(uint8_t, ((uint8_t *)&t261 + 0), ((uint8_t)37ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t261 + 8), t259);
                                    void * t262 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t258, &t261, t260);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t262;
                                }
                            }
                        }
                    }
                    {
                        void * t263 = gm_l17;
                        gm_t88rcucg1b7uk t264 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t263));
                        gm_b16_8 t265 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                        void * t266 = gm_l17;
                        gm_tl874t2atnlh3 t267 = gm_l5;
                        void * t268 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t264, t265, t266, t267);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t268;
                        goto gm_fret;
                    }
                }
gm_lb2:;
            }
            {
                {
                    gm_b16_8 t269 = gm_l3;
                    gm_b16_8 t270;
                    GM_ST(void *, (uint8_t *)&t270, (void *)(gm_sbl3pbs9195ho));
                    GM_ST(uintptr_t, (uint8_t *)&t270 + 8, (uintptr_t)(3));
                    uint8_t t271 = (gm_eq0iqiubfm7e(((uint8_t *)&t269), ((uint8_t *)&t270)));
                    if (!t271) {
                        goto gm_lb27;
                    }
                    void * t272 = gm_l0;
                    gm_b16_8 t273 = gm_l4;
                    gm_b16_8 t274 = gm_l3;
                    gm_tl874t2atnlh3 t275 = gm_l5;
                    uint8_t t276 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t272, t273, ((uint64_t)0ULL), t274, t275);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t277 = (uint8_t)!t276;
                    if (t277) {
                        void * t278 = gm_l0;
                        void * t279 = GM_LD(void *, (((uint8_t *)t278) + 384));
                        gm_tl874t2atnlh3 t280 = gm_l5;
                        void * t281 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t279, t280);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t281;
                        goto gm_fret;
                    }
                    void * t282 = gm_l6;
                    gm_t88rcucg1b7uk t283 = gm_l9;
                    uint8_t t284 = gm_f_is_signed_integer_s66djm7(t282, GM_CONV(gm_csguankko4lmhd, t283));
                    if (t284) {
                        gm_l59 = ((uint8_t)1);
                    } else {
                        void * t285 = gm_l6;
                        gm_t88rcucg1b7uk t286 = gm_l9;
                        uint8_t t287 = gm_f_is_float_3jk89qu(t285, GM_CONV(gm_csguankko4lmhd, t286));
                        gm_l59 = t287;
                    }
                    uint8_t t288 = gm_l59;
                    uint8_t t289 = (uint8_t)!t288;
                    if (t289) {
                        void * t290 = gm_l0;
                        gm_tl874t2atnlh3 t291 = gm_l5;
                        void * t292 = gm_l0;
                        gm_t88rcucg1b7uk t293 = gm_l9;
                        gm_b16_8 t294 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t292, t293);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t295;
                        GM_ST(gm_b16_8, ((uint8_t *)&t295 + 0), t294);
                        gm_b16_8 t296 = gm_f_format_gmfdekn_sso7d0d((void *)NULL, cx, NULL, t295);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t297 = GM_LD(gm_b16_8, ((uint8_t *)&t296));
                        gm_b0_1 t298 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t290, t291, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t299 = gm_l0;
                        void * t300 = GM_LD(void *, (((uint8_t *)t299) + 384));
                        gm_tl874t2atnlh3 t301 = gm_l5;
                        void * t302 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t300, t301);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t302;
                        goto gm_fret;
                    }
                    {
                        gm_trqfvmjtt4sij t303;
                        gm_f_list_vp1djv1_2_sso7d0d((void *)&t303, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l39 = t303;
                    }
                    gm_l41 = ((uint64_t)0ULL);
                    uint64_t t304 = gm_l8;
                    gm_l40 = t304;
                    {
                        for (;;) {
                            uint64_t t305 = gm_l41;
                            uint64_t t306 = gm_l40;
                            uint8_t t307 = (t305 < t306);
                            if (!t307) {
                                goto gm_lb28;
                            }
                            {
                                {
                                    {
                                        uint64_t t308 = gm_l41;
                                        gm_l42 = t308;
                                        void * t309 = (void *)((uint8_t *)&F.l39);
                                        gm_t88rcucg1b7uk t310 = gm_l9;
                                        void * t311 = gm_l0;
                                        void * t312 = gm_l11;
                                        gm_t88rcucg1b7uk t313 = gm_l9;
                                        uint64_t t314 = gm_l42;
                                        gm_t15hmfia7l7vj t315;
                                        GM_ST(uint8_t, (uint8_t *)&t315 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t315 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t315 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t315 + 8, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t315 + 0), ((uint8_t)20ULL));
                                        void * t316 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t311, t312, t313, t314);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tn3r4rvlh0rsv t317;
                                        GM_ST(void *, ((uint8_t *)&t317 + 0), t316);
                                        gm_l43 = t317;
                                        void * t318 = (void *)((uint8_t *)&gm_l43);
                                        uint64_t t319 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t320;
                                        GM_ST(void *, (uint8_t *)&t320, (void *)(((uint8_t *)t318 + (uintptr_t)((uint64_t)0ULL) * 8)));
                                        GM_ST(uintptr_t, (uint8_t *)&t320 + 8, (uintptr_t)(t319));
                                        gm_tl874t2atnlh3 t321 = gm_l5;
                                        void * t322 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t315, t310, t320, t321);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b0_1 t323 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t309, &(*(gm_tu9od693vb52r *)((uint8_t *)t322)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb31;
                                    }
gm_lb32:;
                                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 205, 13);
                                }
gm_lb31:;
                            }
gm_lb30:;
                            uint64_t t324 = gm_l41;
                            uint64_t t325 = (uint64_t)((uint64_t)t324 + (uint64_t)((uint64_t)1ULL));
                            gm_l41 = t325;
                        }
                    }
gm_lb28:;
                    {
                        gm_t88rcucg1b7uk t326 = gm_l2;
                        gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                        gm_tl874t2atnlh3 t328 = gm_l5;
                        gm_t2utdmquh0c0o t329;
                        memset(&t329, 0, sizeof t329);
                        GM_ST(uint8_t, ((uint8_t *)&t329 + 0), ((uint8_t)37ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t329 + 8), t327);
                        void * t330 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t326, &t329, t328);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l44 = t330;
                    }
                    gm_t88rcucg1b7uk t331 = gm_l2;
                    gm_b16_8 t332 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    void * t333 = gm_l44;
                    gm_tl874t2atnlh3 t334 = gm_l5;
                    void * t335 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t331, t332, t333, t334);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t335;
                    goto gm_fret;
                }
gm_lb27:;
            }
            {
                {
                    gm_b16_8 t336 = gm_l3;
                    gm_b16_8 t337;
                    GM_ST(void *, (uint8_t *)&t337, (void *)(gm_s6fdn1h3c830p));
                    GM_ST(uintptr_t, (uint8_t *)&t337 + 8, (uintptr_t)(4));
                    uint8_t t338 = (gm_eq0iqiubfm7e(((uint8_t *)&t336), ((uint8_t *)&t337)));
                    if (!t338) {
                        goto gm_lb33;
                    }
                    void * t339 = gm_l0;
                    gm_b16_8 t340 = gm_l4;
                    gm_b16_8 t341 = gm_l3;
                    gm_tl874t2atnlh3 t342 = gm_l5;
                    uint8_t t343 = gm_f_arity_vmamjfj_sso7d0d((void *)NULL, cx, NULL, t339, t340, ((uint64_t)0ULL), t341, t342);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t344 = (uint8_t)!t343;
                    if (t344) {
                        void * t345 = gm_l0;
                        void * t346 = GM_LD(void *, (((uint8_t *)t345) + 384));
                        gm_tl874t2atnlh3 t347 = gm_l5;
                        void * t348 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t346, t347);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t348;
                        goto gm_fret;
                    }
                    void * t349 = gm_l6;
                    gm_t88rcucg1b7uk t350 = gm_l9;
                    uint8_t t351 = gm_f_is_float_3jk89qu(t349, GM_CONV(gm_csguankko4lmhd, t350));
                    uint8_t t352 = (uint8_t)!t351;
                    if (t352) {
                        void * t353 = gm_l0;
                        gm_tl874t2atnlh3 t354 = gm_l5;
                        void * t355 = gm_l0;
                        gm_t88rcucg1b7uk t356 = gm_l9;
                        gm_b16_8 t357 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t355, t356);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tnpifv20irnph t358;
                        GM_ST(gm_b16_8, ((uint8_t *)&t358 + 0), t357);
                        gm_b16_8 t359 = gm_f_format_mcgdakk_sso7d0d((void *)NULL, cx, NULL, t358);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t360 = GM_LD(gm_b16_8, ((uint8_t *)&t359));
                        gm_b0_1 t361 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t353, t354, t360);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t362 = gm_l0;
                        void * t363 = GM_LD(void *, (((uint8_t *)t362) + 384));
                        gm_tl874t2atnlh3 t364 = gm_l5;
                        void * t365 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t363, t364);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t365;
                        goto gm_fret;
                    }
                    gm_l45 = ((void *)0);
                    gm_l47 = ((uint64_t)0ULL);
                    uint64_t t366 = gm_l8;
                    gm_l46 = t366;
                    {
                        for (;;) {
                            uint64_t t367 = gm_l47;
                            uint64_t t368 = gm_l46;
                            uint8_t t369 = (t367 < t368);
                            if (!t369) {
                                goto gm_lb34;
                            }
                            {
                                {
                                    {
                                        uint64_t t370 = gm_l47;
                                        gm_l48 = t370;
                                        void * t371 = gm_l0;
                                        void * t372 = gm_l11;
                                        gm_t88rcucg1b7uk t373 = gm_l9;
                                        uint64_t t374 = gm_l48;
                                        void * t375 = gm_f_math_elem_iuerhch_sso7d0d((void *)NULL, cx, NULL, t371, t372, t373, t374);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l49 = t375;
                                        void * t376 = gm_l0;
                                        gm_ts6oqppjh0ba3 t377 = gm_l12;
                                        void * t378 = gm_l49;
                                        void * t379 = gm_l49;
                                        gm_tl874t2atnlh3 t380 = gm_l5;
                                        void * t381 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t376, t377, t378, t379, t380);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l50 = t381;
                                        {
                                            {
                                                uint8_t t382 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l45)) != 0);
                                                if (!t382) {
                                                    goto gm_lb40;
                                                }
                                                void * t383 = GM_LD(void *, ((uint8_t *)&gm_l45));
                                                gm_l51 = t383;
                                                void * t384 = gm_l0;
                                                gm_ts6oqppjh0ba3 t385 = gm_l13;
                                                void * t386 = gm_l51;
                                                void * t387 = gm_l50;
                                                gm_tl874t2atnlh3 t388 = gm_l5;
                                                void * t389 = gm_f_arith_op_hsstk43_sso7d0d((void *)NULL, cx, NULL, t384, t385, t386, t387, t388);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_l60 = t389;
                                                goto gm_lb39;
                                            }
gm_lb40:;
                                            void * t390 = gm_l50;
                                            gm_l60 = t390;
                                        }
gm_lb39:;
                                        void * t391 = gm_l60;
                                        gm_l45 = t391;
                                        goto gm_lb37;
                                    }
gm_lb38:;
                                    gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 216, 13);
                                }
gm_lb37:;
                            }
gm_lb36:;
                            uint64_t t392 = gm_l47;
                            uint64_t t393 = (uint64_t)((uint64_t)t392 + (uint64_t)((uint64_t)1ULL));
                            gm_l47 = t393;
                        }
                    }
gm_lb34:;
                    uint8_t t394 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l45)) != 0);
                    if (t394) {
                        void * t395 = GM_LD(void *, ((uint8_t *)&gm_l45));
                        gm_l52 = t395;
                    } else {
                        void * t396 = gm_l0;
                        void * t397 = GM_LD(void *, (((uint8_t *)t396) + 384));
                        gm_tl874t2atnlh3 t398 = gm_l5;
                        void * t399 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t397, t398);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t399;
                        goto gm_fret;
                    }
                    gm_t88rcucg1b7uk t400 = gm_l9;
                    void * t401 = gm_l52;
                    gm_tn3r4rvlh0rsv t402;
                    GM_ST(void *, ((uint8_t *)&t402 + 0), t401);
                    gm_t15hmfia7l7vj t403;
                    GM_ST(uint8_t, (uint8_t *)&t403 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t403 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t403 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t403 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t403 + 0), ((uint8_t)27ULL));
                    gm_l53 = t402;
                    void * t404 = (void *)((uint8_t *)&gm_l53);
                    uint64_t t405 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t406;
                    GM_ST(void *, (uint8_t *)&t406, (void *)(((uint8_t *)t404 + (uintptr_t)((uint64_t)0ULL) * 8)));
                    GM_ST(uintptr_t, (uint8_t *)&t406 + 8, (uintptr_t)(t405));
                    gm_tl874t2atnlh3 t407 = gm_l5;
                    void * t408 = gm_f_builtin_a7cjd7d_sso7d0d((void *)NULL, cx, NULL, t403, t400, t406, t407);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l54 = t408;
                    void * t409 = gm_l54;
                    gm_t88rcucg1b7uk t410 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t409));
                    gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    void * t412 = gm_l54;
                    gm_tl874t2atnlh3 t413 = gm_l5;
                    void * t414 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t410, t411, t412, t413);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t414;
                    goto gm_fret;
                }
gm_lb33:;
            }
            {
                {
                    goto gm_lb1;
                }
gm_lb41:;
                gm_trap("no match arm matched the scrutinee", gm_srci09ctgf0djoe, 163, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t415 = gm_l3;
        gm_thktgfdqiu183 t416 = GM_LD(gm_thktgfdqiu183, ((uint8_t *)gm_c1erfstgsme));
        uint8_t t417 = 0;
        for (uintptr_t i = 0; i < (uintptr_t)(28); i++) if (gm_eq0iqiubfm7e(((uint8_t *)&t416) + i * 16, ((uint8_t *)&t415))) { t417 = 1; break; }
        uint8_t t418 = (uint8_t)(t417);
        if (t418) {
            gm_l61 = ((uint8_t)1);
        } else {
            gm_b16_8 t419 = gm_l3;
            gm_b16_8 t420;
            GM_ST(void *, (uint8_t *)&t420, (void *)(gm_sbb1ri5er9djq));
            GM_ST(uintptr_t, (uint8_t *)&t420 + 8, (uintptr_t)(3));
            gm_b16_8 t421;
            GM_ST(void *, (uint8_t *)&t421, (void *)(gm_snivf25e5fme8));
            GM_ST(uintptr_t, (uint8_t *)&t421 + 8, (uintptr_t)(5));
            gm_b16_8 t422;
            GM_ST(void *, (uint8_t *)&t422, (void *)(gm_s4pmpk07ugvq6));
            GM_ST(uintptr_t, (uint8_t *)&t422 + 8, (uintptr_t)(4));
            gm_tfeab279c16rr t423;
            GM_ST(gm_b16_8, ((uint8_t *)&t423 + 0), t420);
            GM_ST(gm_b16_8, ((uint8_t *)&t423 + 16), t421);
            GM_ST(gm_b16_8, ((uint8_t *)&t423 + 32), t422);
            uint8_t t424 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t423) + 0, ((uint8_t *)&t419))) t424 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t423) + 16, ((uint8_t *)&t419))) t424 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t423) + 32, ((uint8_t *)&t419))) t424 = 1;
            uint8_t t425 = (uint8_t)(t424);
            gm_l61 = t425;
        }
        uint8_t t426 = gm_l61;
        if (t426) {
            gm_b16_8 t427 = gm_l3;
            gm_tnpifv20irnph t428;
            GM_ST(gm_b16_8, ((uint8_t *)&t428 + 0), t427);
            gm_b16_8 t429 = gm_f_format_86pfrlj_sso7d0d((void *)NULL, cx, NULL, t428);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t430 = GM_LD(gm_b16_8, ((uint8_t *)&t429));
            gm_l55 = t430;
        } else {
            gm_b16_8 t431;
            GM_ST(void *, (uint8_t *)&t431, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t431 + 8, (uintptr_t)(0));
            gm_l55 = t431;
        }
        void * t432 = gm_l0;
        gm_tl874t2atnlh3 t433 = gm_l5;
        gm_b16_8 t434 = gm_l3;
        gm_b16_8 t435 = gm_l55;
        gm_t6j6smj7qoctu t436;
        GM_ST(gm_b16_8, ((uint8_t *)&t436 + 0), t434);
        GM_ST(gm_b16_8, ((uint8_t *)&t436 + 16), t435);
        gm_b16_8 t437 = gm_f_format_iepqo20_sso7d0d((void *)NULL, cx, NULL, &t436);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t438 = GM_LD(gm_b16_8, ((uint8_t *)&t437));
        gm_b0_1 t439 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t432, t433, t438);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t440 = gm_l0;
        void * t441 = GM_LD(void *, (((uint8_t *)t440) + 384));
        gm_tl874t2atnlh3 t442 = gm_l5;
        void * t443 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t441, t442);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t443;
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
extern __attribute__((aligned(4))) uint8_t gm_f_plain_2q99tjm(void * a0, gm_csguankko4lmhd a1);
