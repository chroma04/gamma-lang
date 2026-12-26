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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c3dq62rrli9_t;
typedef struct { const void *f0; const void *f1; const void *f2; uint8_t f3[8]; } gm_cjlj93gp0or_t;
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; } gm_t2abnvcnt53ot;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; } f1; } gm_t8c5h7u09n10a;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t f6; uint8_t f7; uint8_t f8; uint8_t f9; uint8_t f10; uint8_t f11; uint8_t f12; uint8_t f13; uint8_t f14; uint8_t f15; uint8_t f16; uint8_t f17; } gm_ta72bg8o6meed;
typedef struct { uint64_t a[3]; } gm_tc0nbpdhofi37;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t2abnvcnt53ot) == 4 && _Alignof(gm_t2abnvcnt53ot) == 1 && offsetof(gm_t2abnvcnt53ot, f0) == 0 && offsetof(gm_t2abnvcnt53ot, f1) == 1 && offsetof(gm_t2abnvcnt53ot, f2) == 2 && offsetof(gm_t2abnvcnt53ot, f3) == 3, "layout of `(u8, u8, u8, u8)`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; uint64_t f3; gm_t3mf58gv9kf3n f4; } gm_t4c7ipjj9s3fp;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t f5; uint8_t f6; uint8_t f7; uint8_t pe[3]; } gm_t88jm1dgsmkjs;
_Static_assert(sizeof(gm_t8c5h7u09n10a) == 16 && _Alignof(gm_t8c5h7u09n10a) == 8 && offsetof(gm_t8c5h7u09n10a, f0) == 0 && offsetof(gm_t8c5h7u09n10a, f1) == 8, "layout of `ParseError`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta72bg8o6meed) == 18 && _Alignof(gm_ta72bg8o6meed) == 1 && offsetof(gm_ta72bg8o6meed, f0) == 0 && offsetof(gm_ta72bg8o6meed, f1) == 1 && offsetof(gm_ta72bg8o6meed, f2) == 2 && offsetof(gm_ta72bg8o6meed, f3) == 3 && offsetof(gm_ta72bg8o6meed, f4) == 4 && offsetof(gm_ta72bg8o6meed, f5) == 5 && offsetof(gm_ta72bg8o6meed, f6) == 6 && offsetof(gm_ta72bg8o6meed, f7) == 7 && offsetof(gm_ta72bg8o6meed, f8) == 8 && offsetof(gm_ta72bg8o6meed, f9) == 9 && offsetof(gm_ta72bg8o6meed, f10) == 10 && offsetof(gm_ta72bg8o6meed, f11) == 11 && offsetof(gm_ta72bg8o6meed, f12) == 12 && offsetof(gm_ta72bg8o6meed, f13) == 13 && offsetof(gm_ta72bg8o6meed, f14) == 14 && offsetof(gm_ta72bg8o6meed, f15) == 15 && offsetof(gm_ta72bg8o6meed, f16) == 16 && offsetof(gm_ta72bg8o6meed, f17) == 17, "layout of `(u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8, u8)`");
_Static_assert(sizeof(gm_tc0nbpdhofi37) == 24 && _Alignof(gm_tc0nbpdhofi37) == 8 && offsetof(gm_tc0nbpdhofi37, a) == 0, "layout of `[3]usize`");
typedef struct { gm_t2lqu8jsj511d f0; uint8_t f1; uint8_t pe[7]; } gm_tc70a9dbbmgkg;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { gm_t3mf58gv9kf3n f0; void * f1; uint64_t f2; uint64_t f3; uint64_t f4; } gm_tjt4ka19str13;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; gm_b16_8 f7; gm_b16_8 f8; gm_b16_8 f9; } gm_tk6rvhh54g86p;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
typedef struct { gm_trqfvmjtt4sij f0; uint64_t f1; uint64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t2792tsg5eg72;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
_Static_assert(sizeof(gm_t4c7ipjj9s3fp) == 56 && _Alignof(gm_t4c7ipjj9s3fp) == 8 && offsetof(gm_t4c7ipjj9s3fp, f0) == 0 && offsetof(gm_t4c7ipjj9s3fp, f1) == 16 && offsetof(gm_t4c7ipjj9s3fp, f2) == 24 && offsetof(gm_t4c7ipjj9s3fp, f3) == 32 && offsetof(gm_t4c7ipjj9s3fp, f4) == 40, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t88jm1dgsmkjs) == 40 && _Alignof(gm_t88jm1dgsmkjs) == 8 && offsetof(gm_t88jm1dgsmkjs, f0) == 0 && offsetof(gm_t88jm1dgsmkjs, f1) == 8 && offsetof(gm_t88jm1dgsmkjs, f2) == 16 && offsetof(gm_t88jm1dgsmkjs, f3) == 32 && offsetof(gm_t88jm1dgsmkjs, f4) == 33 && offsetof(gm_t88jm1dgsmkjs, f5) == 34 && offsetof(gm_t88jm1dgsmkjs, f6) == 35 && offsetof(gm_t88jm1dgsmkjs, f7) == 36, "layout of `Info`");
_Static_assert(sizeof(gm_tc70a9dbbmgkg) == 24 && _Alignof(gm_tc70a9dbbmgkg) == 8 && offsetof(gm_tc70a9dbbmgkg, f0) == 0 && offsetof(gm_tc70a9dbbmgkg, f1) == 16, "layout of `?(u64, u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; gm_t6j6smj7qoctu v1; gm_b16_8 v2; } f1; } gm_tj63kbqqj2092;
_Static_assert(sizeof(gm_tjt4ka19str13) == 48 && _Alignof(gm_tjt4ka19str13) == 8 && offsetof(gm_tjt4ka19str13, f0) == 0 && offsetof(gm_tjt4ka19str13, f1) == 16 && offsetof(gm_tjt4ka19str13, f2) == 24 && offsetof(gm_tjt4ka19str13, f3) == 32 && offsetof(gm_tjt4ka19str13, f4) == 40, "layout of `Arena`");
_Static_assert(sizeof(gm_tk6rvhh54g86p) == 160 && _Alignof(gm_tk6rvhh54g86p) == 8 && offsetof(gm_tk6rvhh54g86p, f0) == 0 && offsetof(gm_tk6rvhh54g86p, f1) == 16 && offsetof(gm_tk6rvhh54g86p, f2) == 32 && offsetof(gm_tk6rvhh54g86p, f3) == 48 && offsetof(gm_tk6rvhh54g86p, f4) == 64 && offsetof(gm_tk6rvhh54g86p, f5) == 80 && offsetof(gm_tk6rvhh54g86p, f6) == 96 && offsetof(gm_tk6rvhh54g86p, f7) == 112 && offsetof(gm_tk6rvhh54g86p, f8) == 128 && offsetof(gm_tk6rvhh54g86p, f9) == 144, "layout of `(string, string, string, string, string, string, string, string, string, string)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; uint64_t f2; void * f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_trqfvmjtt4sij f6; gm_tc0nbpdhofi37 f7; gm_trqfvmjtt4sij f8; uint8_t f9; uint8_t pe[7]; } gm_tmedovnrnumn6;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; } gm_tr8dvlu9ik4gj;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
typedef struct { uint64_t f0; uint8_t f1; uint8_t f2; uint8_t p3[6]; gm_tc70a9dbbmgkg f3; uint8_t f4; uint8_t pe[7]; } gm_tsnno3vacsa4v;
_Static_assert(sizeof(gm_t2792tsg5eg72) == 64 && _Alignof(gm_t2792tsg5eg72) == 8 && offsetof(gm_t2792tsg5eg72, f0) == 0 && offsetof(gm_t2792tsg5eg72, f1) == 40 && offsetof(gm_t2792tsg5eg72, f2) == 48 && offsetof(gm_t2792tsg5eg72, f3) == 56, "layout of `Diagnostics`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
_Static_assert(sizeof(gm_tj63kbqqj2092) == 40 && _Alignof(gm_tj63kbqqj2092) == 8 && offsetof(gm_tj63kbqqj2092, f0) == 0 && offsetof(gm_tj63kbqqj2092, f1) == 8, "layout of `Item`");
typedef struct { gm_t3fcbuehh3bs2 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tm4pc0emhrv1g;
_Static_assert(sizeof(gm_tmedovnrnumn6) == 232 && _Alignof(gm_tmedovnrnumn6) == 8 && offsetof(gm_tmedovnrnumn6, f0) == 0 && offsetof(gm_tmedovnrnumn6, f1) == 8 && offsetof(gm_tmedovnrnumn6, f2) == 24 && offsetof(gm_tmedovnrnumn6, f3) == 32 && offsetof(gm_tmedovnrnumn6, f4) == 40 && offsetof(gm_tmedovnrnumn6, f5) == 80 && offsetof(gm_tmedovnrnumn6, f6) == 120 && offsetof(gm_tmedovnrnumn6, f7) == 160 && offsetof(gm_tmedovnrnumn6, f8) == 184 && offsetof(gm_tmedovnrnumn6, f9) == 224, "layout of `Lexer`");
_Static_assert(sizeof(gm_tr8dvlu9ik4gj) == 120 && _Alignof(gm_tr8dvlu9ik4gj) == 8 && offsetof(gm_tr8dvlu9ik4gj, f0) == 0 && offsetof(gm_tr8dvlu9ik4gj, f1) == 40 && offsetof(gm_tr8dvlu9ik4gj, f2) == 80, "layout of `Extras`");
_Static_assert(sizeof(gm_tsnno3vacsa4v) == 48 && _Alignof(gm_tsnno3vacsa4v) == 8 && offsetof(gm_tsnno3vacsa4v, f0) == 0 && offsetof(gm_tsnno3vacsa4v, f1) == 8 && offsetof(gm_tsnno3vacsa4v, f2) == 9 && offsetof(gm_tsnno3vacsa4v, f3) == 16 && offsetof(gm_tsnno3vacsa4v, f4) == 40, "layout of `Frame`");
typedef struct { gm_tsnno3vacsa4v f0; uint8_t f1; uint8_t pe[7]; } gm_ttlblounidicj;
_Static_assert(sizeof(gm_tm4pc0emhrv1g) == 48 && _Alignof(gm_tm4pc0emhrv1g) == 8 && offsetof(gm_tm4pc0emhrv1g, f0) == 0 && offsetof(gm_tm4pc0emhrv1g, f1) == 32, "layout of `Token`");
_Static_assert(sizeof(gm_ttlblounidicj) == 56 && _Alignof(gm_ttlblounidicj) == 8 && offsetof(gm_ttlblounidicj, f0) == 0 && offsetof(gm_ttlblounidicj, f1) == 48, "layout of `?Frame`");
struct gm_fr_aligned_with_s024agj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_all_white_1b9moim {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_allocator_5m783ja {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_column_r91o38o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_continues_line_2cliit4 {
    gm_frame h;
    gm_t88jm1dgsmkjs l0; /* info */
    uint8_t ret;
};
struct gm_fr_continues_with_name_ejtvq2k {
    gm_frame h;
    gm_t88jm1dgsmkjs l1; /* info */
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_26uqnl1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_aii0n0l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_ectdopm_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_diagnostics_n3kkhf4 {
    gm_frame h;
    gm_t2792tsg5eg72 ret;
};
struct gm_fr_empty_slice_1th396a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_lpi80k4_4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ojmeji2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_p5lo8ed_3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rqd6vee {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_exhausted_390002a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_get_t1u93iu {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_has_errors_if7ai0m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hash_map_ss6fp5u {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_indent_of_i911gpd {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_is_line_string_4eahh26 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_punct_char_3bc3hom {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_word_kb7cdmu {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_keeps_padding_m0v49h1 {
    gm_frame h;
    gm_t88jm1dgsmkjs l1; /* prev */
    gm_t88jm1dgsmkjs l2; /* cur */
    uint8_t ret;
};
struct gm_fr_layout_ufvu3cq {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* infos */
    gm_trqfvmjtt4sij l5; /* items */
    gm_t88jm1dgsmkjs l10; /* info */
    gm_t4c7ipjj9s3fp l11; /* merges */
    gm_trqfvmjtt4sij l12; /* out */
    gm_trqfvmjtt4sij l16; /* stack */
    gm_tj63kbqqj2092 l27; /* item */
    gm_ttlblounidicj l35; /* f */
    gm_tsnno3vacsa4v l37; /* fr */
    gm_tsnno3vacsa4v l45; /* f */
    gm_tsnno3vacsa4v l49; /* f */
    gm_t88jm1dgsmkjs l56; /* info */
    gm_t88jm1dgsmkjs l60; /* pinfo */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lex_dc8mbmf {
    gm_frame h;
    gm_tmedovnrnumn6 l3; /* lx */
    gm_tr8dvlu9ik4gj ret;
};
struct gm_fr_lexes_apart_9scqa7n {
    gm_frame h;
    gm_tjt4ka19str13 l2; /* scratch */
    gm_trqfvmjtt4sij l3; /* joined */
    gm_t2792tsg5eg72 l4; /* diags */
    gm_tr8dvlu9ik4gj l5; /* lexed */
    gm_tm4pc0emhrv1g l11; /* t */
    uint8_t ret;
    uint8_t w0;
};
struct gm_fr_line_end_jm825k5 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_list_f0gjjbh_4 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_g3vmkan_3 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_prbqo9j {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_merges_with_tail_ijmh3nm {
    gm_frame h;
    gm_tjt4ka19str13 l4; /* scratch */
    gm_trqfvmjtt4sij l5; /* joined */
    gm_t2792tsg5eg72 l6; /* diags */
    gm_tr8dvlu9ik4gj l7; /* lexed */
    gm_tm4pc0emhrv1g l10; /* t */
    uint8_t ret;
    uint8_t w1;
};
struct gm_fr_new_jr5ejs0 {
    gm_frame h;
    gm_tjt4ka19str13 ret;
};
struct gm_fr_next_tok_qap88op {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_out_column_hr4hgng {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_pop_f3uajlg_3 {
    gm_frame h;
    gm_tsnno3vacsa4v l2; /* x */
    gm_ttlblounidicj ret;
};
struct gm_fr_push_1e500nc_4 {
    gm_frame h;
    gm_tj63kbqqj2092 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_8h1r7s6_3 {
    gm_frame h;
    gm_tsnno3vacsa4v l1; /* x */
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
struct gm_fr_regrow_o86m6d7_4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_r51vrc8_3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_relative_column_ctuu0pd {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_scan_gap_tkq0f9l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_non_white_o0cd8c4 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_operator_e41epnv {
    gm_frame h;
    gm_t88jm1dgsmkjs l0; /* info */
    uint8_t ret;
};
struct gm_fr_trim_end_d3d35bq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_would_merge_44g1m96 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_write_line_string_52gkeoc {
    gm_frame h;
    gm_b0_1 ret;
};
gm_t3mf58gv9kf3n gm_dt3t1u951rul_s8bq5vr_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3t1u951rul_s8bq5vr_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb44cb3cf1n(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint8_t gm_f_aligned_with_s024agj(gm_b16_8 a0, uint64_t a1, uint8_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) uint8_t gm_f_all_white_1b9moim(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0);
__attribute__((aligned(4))) uint64_t gm_f_char_count_76unqru(gm_b16_8 a0);
__attribute__((aligned(4))) uint64_t gm_f_char_offset_kr8000h(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_classify_e96658j(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_classify_e96658j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_classify_e96658j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_column_r91o38o(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_continues_line_2cliit4(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_continues_line_2cliit4_c(gm_t88jm1dgsmkjs a0);
__attribute__((aligned(4))) uint8_t gm_f_continues_with_name_ejtvq2k(gm_b16_8 a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_continues_with_name_ejtvq2k_c(gm_b16_8 a0, gm_t88jm1dgsmkjs a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_26uqnl1(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_aii0n0l(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_ectdopm_2(void * a0);
__attribute__((aligned(4))) void gm_f_deinit_p1kmdo2(void * a0);
__attribute__((aligned(4))) void gm_f_deinit_sejdpqv(void * a0);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_1th396a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lpi80k4_4(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojmeji2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p5lo8ed_3(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rqd6vee(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_h7591bf(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_t1u93iu(void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_errors_if7ai0m(void * a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_ss6fp5u(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_ss6fp5u_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_hash_map_ss6fp5u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) uint64_t gm_f_indent_of_i911gpd(gm_b16_8 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_hdeg351(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_line_string_4eahh26(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_is_punct_char_3bc3hom(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_is_word_kb7cdmu(uint8_t a0);
__attribute__((aligned(4))) uint8_t gm_f_keeps_padding_m0v49h1(gm_b16_8 a0, const void * a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_keeps_padding_m0v49h1_c(gm_b16_8 a0, gm_t88jm1dgsmkjs a1, gm_t88jm1dgsmkjs a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_last_line_hk6q5l4(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_layout_ufvu3cq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_layout_ufvu3cq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_layout_ufvu3cq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_lex_dc8mbmf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_lexes_apart_9scqa7n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_lexes_apart_9scqa7n_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_lexes_apart_9scqa7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint64_t gm_f_line_end_jm825k5(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) uint64_t gm_f_line_start_pl10jt5(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_f0gjjbh_4(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_f0gjjbh_4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_f0gjjbh_4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_3(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_merges_with_tail_ijmh3nm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_merges_with_tail_ijmh3nm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_merges_with_tail_ijmh3nm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) void gm_f_new_lexer_dm12g12_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_next_tok_qap88op(gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_only_spaces_bvta5sq(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_out_column_hr4hgng(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f3uajlg_3(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1e500nc_4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1e500nc_4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1e500nc_4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_spaces_732bua4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_spaces_732bua4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_spaces_732bua4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_fmu1emq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_fmu1emq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_fmu1emq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o86m6d7_4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o86m6d7_4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o86m6d7_4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) uint64_t gm_f_relative_column_ctuu0pd(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_replace_lf6hcmn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_replace_lf6hcmn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_replace_lf6hcmn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_run_v26is74_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_run_v26is74_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_run_v26is74_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_scan_gap_tkq0f9l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_scan_gap_tkq0f9l_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_scan_gap_tkq0f9l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_non_white_o0cd8c4(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_starts_with_operator_e41epnv(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_starts_with_operator_e41epnv_c(gm_t88jm1dgsmkjs a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_2s9sjo2(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_d3d35bq(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_jv6c0jh(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_would_merge_44g1m96(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_would_merge_44g1m96_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_would_merge_44g1m96_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_line_string_52gkeoc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_line_string_52gkeoc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_line_string_52gkeoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
extern const gm_c3dq62rrli9_t gm_c3dq62rrli9[1] __attribute__((aligned(8)));
extern const gm_cjlj93gp0or_t gm_cjlj93gp0or[1] __attribute__((aligned(8)));
extern void *const gm_hd3t1u951rul[];
extern void *const gm_hd3t1u951rul_s8bq5vr[];
extern void *const gm_hd3t1u951rul_sso7d0d[];
extern const uint8_t gm_s1c4sfff8ac39[7];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p8gug7bvl1p[3];
extern const uint8_t gm_s48ashbog6rv5[2];
extern const uint8_t gm_s920dpvvv6cej[4];
extern const uint8_t gm_s9es2tos1bhfp[5];
extern const uint8_t gm_s9thn30bn7mdj[14];
extern const uint8_t gm_sc8o4oaph9gbr[2];
extern const uint8_t gm_sec6dmbivc7bs[13];
extern const uint8_t gm_seccpktgmrevt[2];
extern const uint8_t gm_sf9a2kg3eo1gs[2];
extern const uint8_t gm_sfi2ha42r1nr2[2];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_sgpdmvc9s0d2p[3];
extern const uint8_t gm_sh40na9qbga3l[2];
extern const uint8_t gm_sidtn67sdk4e0[7];
extern const uint8_t gm_sjfg2291kjugh[4];
extern const uint8_t gm_skmt2kt2p7v0u[3];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl9nvct67or45[3];
extern const uint8_t gm_slpo22sjs83b1[5];
extern const uint8_t gm_sm8obe455p2d9[3];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_soqt3jnmovq5l[4];
extern const uint8_t gm_spi47lg4tr80j[3];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srceoep1gquqdsq[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcip69en21ht7v[];
extern const char gm_srcrchqfd7obmqe[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srh29phg8b30r[4];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_ss67f0gmfen1m[3];
extern const uint8_t gm_svbhcvlahd4n2[3];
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
inline __attribute__((aligned(4))) uint8_t gm_f_all_white_1b9moim(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_all_white_1b9moim F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_start_jv6c0jh(t2);
    gm_l1 = t3;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_5m783ja(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_allocator_5m783ja F;
    void * gm_l0; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = t2;
    void * t4 = (void *)((uint8_t *)gm_cjlj93gp0or);
    gm_t3mf58gv9kf3n t5;
    GM_ST(void *, ((uint8_t *)&t5 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t5 + 8), t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
gm_fprop:
    return GM_CONV(gm_cs6mnftt383dnt, F.ret);
}
inline __attribute__((aligned(4))) uint64_t gm_f_column_r91o38o(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_column_r91o38o F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* pos */
    GM_STACK_CHECK_SHALLOW(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t6 = (uintptr_t)t4;
    if (t5 > t6 || t6 > (uintptr_t)t3) gm_trap_slice(t5, t6, t3, gm_srcrchqfd7obmqe, 39, 80);
    uint64_t t7 = ((uintptr_t)t4) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(((uint8_t *)t2 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(t7));
    gm_b16_8 t9 = gm_f_last_line_hk6q5l4(t8);
    uint64_t t10 = gm_f_char_count_76unqru(t9);
    F.ret = t10;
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
inline __attribute__((aligned(4))) void gm_f_deinit_26uqnl1(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_26uqnl1 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)40ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_rqd6vee();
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
inline __attribute__((aligned(4))) void gm_f_deinit_aii0n0l(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_aii0n0l F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)40ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_lpi80k4_4();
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
inline __attribute__((aligned(4))) void gm_f_deinit_ectdopm_2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_ectdopm_2 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)48ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_p5lo8ed_3();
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) void gm_f_diagnostics_n3kkhf4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_diagnostics_n3kkhf4 F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_prbqo9j_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_lpi80k4_4(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_lpi80k4_4 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ojmeji2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ojmeji2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_p5lo8ed_3(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_p5lo8ed_3 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rqd6vee(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_rqd6vee F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_390002a F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_node *pn4 = gm_find(cx, 587034433);
    if (!pn4) gm_trap("no handler installed for effect `Alloc`", gm_srcf5u59b6eh8ac, 33, 37);
    ((gm_b0_1 (*)(void *, gm_node *, gm_node *, uint64_t, uint64_t))pn4->clauses[1])(pn4->env, pn4->hctx, pn4, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_390002a F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_390002a_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_exhausted_390002a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_exhausted_390002a F;
    gm_t3mf58gv9kf3n gm_l0; /* self */
    uint64_t gm_l1; /* size */
    uint64_t gm_l2; /* align */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l1;
    uint64_t t3 = gm_l2;
    gm_f_exhausted_390002a(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env), t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __builtin_unreachable();
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_s3ehn79((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t13, t14, t15);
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
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_get_t1u93iu(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_t1u93iu F;
    void * gm_l0; /* m */
    gm_t6j6smj7qoctu gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 146u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_h7591bf(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_tqs5p4n2tq19v t7;
        memset(&t7, 0, sizeof t7);
        F.ret = t7;
        goto gm_fret;
    }
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t8) + 8));
    uint64_t t11 = gm_l2;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 149, 12);
    uint8_t t12 = GM_LD(uint8_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 40) + 33));
    gm_tqs5p4n2tq19v t13;
    GM_ST(uint8_t, ((uint8_t *)&t13), t12);
    ((uint8_t *)&t13)[1] = 1;
    F.ret = t13;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_hash_map_ss6fp5u(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_ss6fp5u F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_f_empty_slice_ojmeji2();
    uint64_t t3 = gm_l0;
    gm_node *pn4 = gm_find(cx, 587034433);
    if (!pn4) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 41, 96);
    gm_t3mf58gv9kf3n t5;
    t5 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn4->clauses[0])(pn4->env, pn4->hctx, pn4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), t3);
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t5);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_ss6fp5u_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_ss6fp5u F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_f_empty_slice_ojmeji2();
    uint64_t t3 = gm_l0;
    gm_t3mf58gv9kf3n t4 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), t3);
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_ss6fp5u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_hash_map_ss6fp5u F;
    uint64_t gm_l0; /* seed */
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_f_empty_slice_ojmeji2();
    uint64_t t3 = gm_l0;
    gm_t3mf58gv9kf3n t4 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), t3);
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint64_t gm_f_indent_of_i911gpd(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_indent_of_i911gpd F;
    gm_b16_8 gm_l0; /* line */
    GM_STACK_CHECK_SHALLOW(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    void * t2 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_f_trim_start_jv6c0jh(t5);
    gm_l1 = t6;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t x10 = t4;
    uint64_t r8 = (uint64_t)(x10 - t7); bool o9 = r8 > x10;
    if (o9) gm_trap("integer overflow in `-`", gm_srcrchqfd7obmqe, 29, 69);
    uint64_t t11 = r8;
    uint64_t t12 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t13 = (uintptr_t)t11;
    if (t12 > t13 || t13 > (uintptr_t)t3) gm_trap_slice(t12, t13, t3, gm_srcrchqfd7obmqe, 29, 61);
    uint64_t t14 = ((uintptr_t)t11) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t15;
    GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t2 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
    uint64_t t16 = gm_f_char_count_76unqru(t15);
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_line_string_4eahh26(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_line_string_4eahh26 F;
    gm_b16_8 gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 51u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s3p8gug7bvl1p));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(2));
    uint8_t t4 = gm_f_starts_with_6vvt01e(t2, t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) uint64_t gm_f_line_end_jm825k5(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_line_end_jm825k5 F;
    gm_b16_8 gm_l0; /* text */
    uint64_t gm_l1; /* pos */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 123u);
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
            uint8_t t13 = (!(t12 == ((uint8_t)10ULL)));
            if (!t13) {
                goto gm_lb1;
            }
            {
                uint64_t t14 = gm_l2;
                uint64_t r15; bool o16 = __builtin_add_overflow(t14, ((uint64_t)1ULL), &r15);
                if (o16) gm_trap("integer overflow in `+`", gm_srcrchqfd7obmqe, 51, 50);
                uint64_t t17 = r15;
                gm_l2 = t17;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    uint64_t t18 = gm_l2;
    F.ret = t18;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_list_f0gjjbh_4(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_f0gjjbh_4 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lpi80k4_4();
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
inline __attribute__((aligned(4))) void gm_f_list_f0gjjbh_4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_f0gjjbh_4 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lpi80k4_4();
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
inline __attribute__((aligned(4))) void gm_f_list_f0gjjbh_4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_f0gjjbh_4 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_lpi80k4_4();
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
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_3(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g3vmkan_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p5lo8ed_3();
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
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g3vmkan_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p5lo8ed_3();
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
inline __attribute__((aligned(4))) void gm_f_list_g3vmkan_3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_g3vmkan_3 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_p5lo8ed_3();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_prbqo9j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_prbqo9j F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_1th396a();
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_jr5ejs0 F;
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_node *pn2 = gm_find(cx, 587034433);
    if (!pn2) gm_trap("no handler installed for effect `Alloc`", gm_srcip69en21ht7v, 43, 55);
    gm_t3mf58gv9kf3n t3;
    t3 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn2->clauses[0])(pn2->env, pn2->hctx, pn2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 0), t3);
    GM_ST(void *, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 16), ((void *)0));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 40), ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_jr5ejs0 F;
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 16), ((void *)0));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 40), ((uint64_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_new_jr5ejs0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_jr5ejs0 F;
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 0), t2);
    GM_ST(void *, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 16), ((void *)0));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 32), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_tjt4ka19str13 *)gm_out) + 40), ((uint64_t)0ULL));
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint64_t gm_f_out_column_hr4hgng(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_out_column_hr4hgng F;
    void * gm_l0; /* out */
    GM_STACK_CHECK_SHALLOW(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)t2));
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_b16_8 t5 = gm_f_last_line_hk6q5l4(t4);
    uint64_t t6 = gm_f_char_count_76unqru(t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_f3uajlg_3(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_f3uajlg_3 F;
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
        memset(&(*(gm_ttlblounidicj *)gm_out), 0, sizeof (*(gm_ttlblounidicj *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 48), 48);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tsnno3vacsa4v t27 = GM_LD(gm_tsnno3vacsa4v, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttlblounidicj *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttlblounidicj *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttlblounidicj *)gm_out) + 52, 0);
        GM_ST(gm_tsnno3vacsa4v, ((uint8_t *)&(*(gm_ttlblounidicj *)gm_out)), t27);
        ((uint8_t *)&(*(gm_ttlblounidicj *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1e500nc_4(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1e500nc_4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lpi80k4_4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o86m6d7_4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1e500nc_4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1e500nc_4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lpi80k4_4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o86m6d7_4_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_1e500nc_4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_1e500nc_4 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_lpi80k4_4();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_o86m6d7_4_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 40), ((uint8_t *)&F.l1), 40);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8h1r7s6_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p5lo8ed_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r51vrc8_3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8h1r7s6_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p5lo8ed_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r51vrc8_3_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_8h1r7s6_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_8h1r7s6_3 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_p5lo8ed_3();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r51vrc8_3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o86m6d7_4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o86m6d7_4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o86m6d7_4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o86m6d7_4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_o86m6d7_4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_o86m6d7_4 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r51vrc8_3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_3_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r51vrc8_3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r51vrc8_3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r51vrc8_3 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_relative_column_ctuu0pd(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_relative_column_ctuu0pd F;
    gm_b16_8 gm_l0; /* line */
    uint64_t gm_l1; /* n */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l3;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = gm_f_char_count_76unqru(t2);
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l0;
    uint64_t t5 = gm_f_indent_of_i911gpd(t4);
    gm_l2 = t5;
    uint64_t t6 = gm_l1;
    uint64_t t7 = gm_l2;
    uint8_t t8 = (t6 > t7);
    if (t8) {
        uint64_t t9 = gm_l1;
        uint64_t t10 = gm_l2;
        uint64_t x13 = t9;
        uint64_t r11 = (uint64_t)(x13 - t10); bool o12 = r11 > x13;
        if (o12) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 493, 17);
        uint64_t t14 = r11;
        gm_l3 = t14;
    } else {
        gm_l3 = ((uint64_t)0ULL);
    }
    uint64_t t15 = gm_l3;
    F.ret = t15;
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_non_white_o0cd8c4(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_with_non_white_o0cd8c4 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 94u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_b16_8 gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t3 = (t2 > ((uint64_t)0ULL));
    if (t3) {
        gm_b16_8 t4 = gm_l0;
        gm_b16_8 t5 = gm_f_trim_start_jv6c0jh(t4);
        gm_l2 = t5;
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t8 = ((t6 == t7));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_d3d35bq(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_end_d3d35bq F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_end_2s9sjo2(t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
gm_t3mf58gv9kf3n gm_dt3t1u951rul_s8bq5vr_0(void *env, gm_node *cx, gm_node *inst) { return gm_f_current_3k4dvai_s8bq5vr(NULL, cx, inst, GM_LD(gm_t3mf58gv9kf3n, env)); }
gm_b0_1 gm_dt3t1u951rul_s8bq5vr_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2) { return gm_f_exhausted_390002a_s8bq5vr(NULL, cx, inst, GM_LD(gm_t3mf58gv9kf3n, env), a1, a2); }
inline __attribute__((aligned(4))) uint8_t gm_f_aligned_with_s024agj(gm_b16_8 a0, uint64_t a1, uint8_t a2, gm_b16_8 a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_aligned_with_s024agj F;
    gm_b16_8 gm_l0; /* line */
    uint64_t gm_l1; /* col */
    uint8_t gm_l2; /* op */
    gm_b16_8 gm_l3; /* text */
    uint64_t gm_l4; /* cut */
    gm_b16_8 gm_l5; /* rest */
    gm_b16_8 gm_l6; /* before */
    uint8_t gm_l7; /* spaced */
    GM_STACK_CHECK_SHALLOW(&F, 386u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_b16_8 t4 = gm_l0;
    uint64_t t5 = gm_f_indent_of_i911gpd(t4);
    uint64_t r6; bool o7 = __builtin_add_overflow(t3, t5, &r6);
    if (o7) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 209, 37);
    uint64_t t8 = r6;
    uint64_t t9 = gm_f_char_offset_kr8000h(t2, t8);
    gm_l4 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t12 = gm_l4;
    uint64_t t13 = (uintptr_t)t12;
    uint64_t t14 = (uintptr_t)t11;
    if (t13 > t14 || t14 > (uintptr_t)t11) gm_trap_slice(t13, t14, t11, gm_srceoep1gquqdsq, 210, 13);
    uint64_t t15 = ((uintptr_t)t11) - (uintptr_t)t12;
    gm_b16_8 t16;
    GM_ST(void *, (uint8_t *)&t16, (void *)(((uint8_t *)t10 + (uintptr_t)t12 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(t15));
    gm_l5 = t16;
    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t19 = gm_l4;
    uint64_t t20 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t21 = (uintptr_t)t19;
    if (t20 > t21 || t21 > (uintptr_t)t18) gm_trap_slice(t20, t21, t18, gm_srceoep1gquqdsq, 211, 15);
    uint64_t t22 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t23;
    GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
    gm_l6 = t23;
    gm_b16_8 t24 = gm_l6;
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(gm_s3p0rbs9hc3lg));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
    uint8_t t26 = gm_f_ends_with_biriu5l(t24, t25);
    if (t26) {
        gm_b16_8 t27 = gm_l6;
        uint8_t t28 = gm_f_all_white_1b9moim(t27);
        uint8_t t29 = (uint8_t)!t28;
        gm_l8 = t29;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t30 = gm_l8;
    gm_l7 = t30;
    uint8_t t31 = gm_l2;
    if (t31) {
        uint8_t t32 = gm_l7;
        if (t32) {
            gm_b16_8 t33 = gm_l5;
            gm_b16_8 t34 = gm_l3;
            uint8_t t35 = gm_f_starts_with_6vvt01e(t33, t34);
            gm_l9 = t35;
        } else {
            gm_l9 = ((uint8_t)0);
        }
        uint8_t t36 = gm_l9;
        F.ret = t36;
        goto gm_fret;
    }
    uint8_t t37 = gm_l7;
    if (t37) {
        gm_b16_8 t38 = gm_l5;
        uint8_t t39 = gm_f_starts_with_non_white_o0cd8c4(t38);
        gm_l10 = t39;
    } else {
        gm_l10 = ((uint8_t)0);
    }
    uint8_t t40 = gm_l10;
    F.ret = t40;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_continues_line_2cliit4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_continues_line_2cliit4 F;
    gm_b16_8 gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 638u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_tf5srh4mp4b3i gm_l6;
    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)a0) + 34));
    if (t25) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)a0) + 35));
        gm_l2 = t26;
    }
    uint8_t t27 = gm_l2;
    if (t27) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 16));
    gm_l1 = t28;
    {
        {
            {
                {
                    gm_b16_8 t29 = gm_l1;
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sgpdmvc9s0d2p));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
                    uint8_t t31 = (gm_eq0iqiubfm7e(((uint8_t *)&t29), ((uint8_t *)&t30)));
                    if (!t31) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_b16_8 t32 = gm_l1;
                    gm_b16_8 t33;
                    GM_ST(void *, (uint8_t *)&t33, (void *)(gm_svbhcvlahd4n2));
                    GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(2));
                    uint8_t t34 = (gm_eq0iqiubfm7e(((uint8_t *)&t32), ((uint8_t *)&t33)));
                    if (!t34) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    gm_b16_8 t35 = gm_l1;
                    gm_b16_8 t36;
                    GM_ST(void *, (uint8_t *)&t36, (void *)(gm_s920dpvvv6cej));
                    GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(3));
                    uint8_t t37 = (gm_eq0iqiubfm7e(((uint8_t *)&t35), ((uint8_t *)&t36)));
                    if (!t37) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    gm_b16_8 t38 = gm_l1;
                    gm_b16_8 t39;
                    GM_ST(void *, (uint8_t *)&t39, (void *)(gm_spi47lg4tr80j));
                    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(2));
                    uint8_t t40 = (gm_eq0iqiubfm7e(((uint8_t *)&t38), ((uint8_t *)&t39)));
                    if (!t40) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    gm_b16_8 t41 = gm_l1;
                    gm_b16_8 t42;
                    GM_ST(void *, (uint8_t *)&t42, (void *)(gm_s9es2tos1bhfp));
                    GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(4));
                    uint8_t t43 = (gm_eq0iqiubfm7e(((uint8_t *)&t41), ((uint8_t *)&t42)));
                    if (!t43) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                goto gm_lb2;
            }
gm_lb3:;
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
gm_lb2:;
        {
            {
                {
                    gm_b16_8 t44 = gm_l1;
                    gm_b16_8 t45;
                    GM_ST(void *, (uint8_t *)&t45, (void *)(gm_sc8o4oaph9gbr));
                    GM_ST(uintptr_t, (uint8_t *)&t45 + 8, (uintptr_t)(1));
                    uint8_t t46 = (gm_eq0iqiubfm7e(((uint8_t *)&t44), ((uint8_t *)&t45)));
                    if (!t46) {
                        goto gm_lb11;
                    }
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_b16_8 t47 = gm_l1;
                    gm_b16_8 t48;
                    GM_ST(void *, (uint8_t *)&t48, (void *)(gm_spod3tmkh25up));
                    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(1));
                    uint8_t t49 = (gm_eq0iqiubfm7e(((uint8_t *)&t47), ((uint8_t *)&t48)));
                    if (!t49) {
                        goto gm_lb12;
                    }
                    goto gm_lb10;
                }
gm_lb12:;
                {
                    gm_b16_8 t50 = gm_l1;
                    gm_b16_8 t51;
                    GM_ST(void *, (uint8_t *)&t51, (void *)(gm_sfqk3rro4g7t0));
                    GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(1));
                    uint8_t t52 = (gm_eq0iqiubfm7e(((uint8_t *)&t50), ((uint8_t *)&t51)));
                    if (!t52) {
                        goto gm_lb13;
                    }
                    goto gm_lb10;
                }
gm_lb13:;
                {
                    gm_b16_8 t53 = gm_l1;
                    gm_b16_8 t54;
                    GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sf9a2kg3eo1gs));
                    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(1));
                    uint8_t t55 = (gm_eq0iqiubfm7e(((uint8_t *)&t53), ((uint8_t *)&t54)));
                    if (!t55) {
                        goto gm_lb14;
                    }
                    goto gm_lb10;
                }
gm_lb14:;
                {
                    gm_b16_8 t56 = gm_l1;
                    gm_b16_8 t57;
                    GM_ST(void *, (uint8_t *)&t57, (void *)(gm_srs1vrn2uaams));
                    GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
                    uint8_t t58 = (gm_eq0iqiubfm7e(((uint8_t *)&t56), ((uint8_t *)&t57)));
                    if (!t58) {
                        goto gm_lb15;
                    }
                    goto gm_lb10;
                }
gm_lb15:;
                {
                    gm_b16_8 t59 = gm_l1;
                    gm_b16_8 t60;
                    GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sfi2ha42r1nr2));
                    GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
                    uint8_t t61 = (gm_eq0iqiubfm7e(((uint8_t *)&t59), ((uint8_t *)&t60)));
                    if (!t61) {
                        goto gm_lb16;
                    }
                    goto gm_lb10;
                }
gm_lb16:;
                {
                    gm_b16_8 t62 = gm_l1;
                    gm_b16_8 t63;
                    GM_ST(void *, (uint8_t *)&t63, (void *)(gm_seccpktgmrevt));
                    GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(1));
                    uint8_t t64 = (gm_eq0iqiubfm7e(((uint8_t *)&t62), ((uint8_t *)&t63)));
                    if (!t64) {
                        goto gm_lb17;
                    }
                    goto gm_lb10;
                }
gm_lb17:;
                {
                    gm_b16_8 t65 = gm_l1;
                    gm_b16_8 t66;
                    GM_ST(void *, (uint8_t *)&t66, (void *)(gm_soqt3jnmovq5l));
                    GM_ST(uintptr_t, (uint8_t *)&t66 + 8, (uintptr_t)(3));
                    uint8_t t67 = (gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                    if (!t67) {
                        goto gm_lb18;
                    }
                    goto gm_lb10;
                }
gm_lb18:;
                {
                    gm_b16_8 t68 = gm_l1;
                    gm_b16_8 t69;
                    GM_ST(void *, (uint8_t *)&t69, (void *)(gm_sjfg2291kjugh));
                    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(3));
                    uint8_t t70 = (gm_eq0iqiubfm7e(((uint8_t *)&t68), ((uint8_t *)&t69)));
                    if (!t70) {
                        goto gm_lb19;
                    }
                    goto gm_lb10;
                }
gm_lb19:;
                goto gm_lb9;
            }
gm_lb10:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb9:;
        {
            goto gm_lb1;
        }
gm_lb20:;
        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 167, 5);
    }
gm_lb1:;
    gm_b16_8 t71;
    GM_ST(void *, (uint8_t *)&t71, (void *)(gm_s9thn30bn7mdj));
    GM_ST(uintptr_t, (uint8_t *)&t71 + 8, (uintptr_t)(13));
    void * t72 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t73)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t73, gm_srceoep1gquqdsq, 172, 30);
    uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t72) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_tf5srh4mp4b3i t75 = gm_f_index_of_hdeg351(t71, t74);
    gm_l6 = t75;
    {
        {
            uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
            if (t76) {
                goto gm_lb22;
            }
            gm_l5 = ((uint8_t)0);
            goto gm_lb21;
        }
gm_lb22:;
        {
            gm_l5 = ((uint8_t)1);
            goto gm_lb21;
        }
gm_lb23:;
        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 172, 5);
    }
gm_lb21:;
    uint8_t t77 = gm_l5;
    if (t77) {
        gm_l4 = ((uint8_t)1);
    } else {
        gm_b16_8 t78 = gm_l1;
        gm_b16_8 t79;
        GM_ST(void *, (uint8_t *)&t79, (void *)(gm_s1c4sfff8ac39));
        GM_ST(uintptr_t, (uint8_t *)&t79 + 8, (uintptr_t)(6));
        uint8_t t80 = (gm_eq0iqiubfm7e(((uint8_t *)&t78), ((uint8_t *)&t79)));
        gm_l4 = t80;
    }
    uint8_t t81 = gm_l4;
    if (t81) {
        gm_l3 = ((uint8_t)1);
    } else {
        gm_b16_8 t82 = gm_l1;
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sidtn67sdk4e0));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(6));
        uint8_t t84 = (gm_eq0iqiubfm7e(((uint8_t *)&t82), ((uint8_t *)&t83)));
        gm_l3 = t84;
    }
    uint8_t t85 = gm_l3;
    F.ret = t85;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_continues_line_2cliit4_c(gm_t88jm1dgsmkjs a0) { return gm_f_continues_line_2cliit4(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_continues_with_name_ejtvq2k(gm_b16_8 a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_continues_with_name_ejtvq2k F;
    gm_b16_8 gm_l0; /* src */
    uint8_t gm_l2; /* c */
    uint8_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l5;
    gm_tqs5p4n2tq19v gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_b16_8 t2 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sl3q52ep6aa53));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(1));
    uint8_t t4 = (!gm_eq0iqiubfm7e(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t5 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    uint8_t t8 = (t7 < t6);
    if (t8) {
        uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)t5) + (uintptr_t)t7 * 1));
        gm_tqs5p4n2tq19v t10;
        GM_ST(uint8_t, ((uint8_t *)&t10), t9);
        ((uint8_t *)&t10)[1] = 1;
        gm_l5 = t10;
    } else {
        gm_tqs5p4n2tq19v t11;
        memset(&t11, 0, sizeof t11);
        gm_l5 = t11;
    }
    gm_tqs5p4n2tq19v t12 = gm_l5;
    gm_l6 = t12;
    uint8_t t13 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
    if (t13) {
        uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
        gm_l2 = t14;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint8_t t15 = gm_l2;
    gm_l3 = t15;
    uint8_t t16 = gm_l3;
    uint8_t t17 = (((uint8_t)97ULL) <= t16);
    if (t17) {
        uint8_t t18 = gm_l3;
        uint8_t t19 = (t18 <= ((uint8_t)122ULL));
        gm_l9 = t19;
    } else {
        gm_l9 = ((uint8_t)0);
    }
    uint8_t t20 = gm_l9;
    if (t20) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint8_t t21 = gm_l2;
        gm_l4 = t21;
        uint8_t t22 = gm_l4;
        uint8_t t23 = (((uint8_t)65ULL) <= t22);
        if (t23) {
            uint8_t t24 = gm_l4;
            uint8_t t25 = (t24 <= ((uint8_t)90ULL));
            gm_l10 = t25;
        } else {
            gm_l10 = ((uint8_t)0);
        }
        uint8_t t26 = gm_l10;
        gm_l8 = t26;
    }
    uint8_t t27 = gm_l8;
    if (t27) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint8_t t28 = gm_l2;
        uint8_t t29 = ((t28 == ((uint8_t)95ULL)));
        gm_l7 = t29;
    }
    uint8_t t30 = gm_l7;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_continues_with_name_ejtvq2k_c(gm_b16_8 a0, gm_t88jm1dgsmkjs a1) { return gm_f_continues_with_name_ejtvq2k(a0, &a1); }
inline __attribute__((aligned(4))) uint8_t gm_f_is_punct_char_3bc3hom(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_punct_char_3bc3hom F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t t2 = gm_l0;
    gm_ta72bg8o6meed t3;
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)45ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 1), ((uint8_t)43ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 2), ((uint8_t)42ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 3), ((uint8_t)47ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 4), ((uint8_t)37ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 5), ((uint8_t)60ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 6), ((uint8_t)62ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 7), ((uint8_t)61ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 8), ((uint8_t)33ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 9), ((uint8_t)38ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 10), ((uint8_t)124ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 11), ((uint8_t)94ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 12), ((uint8_t)126ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 13), ((uint8_t)46ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 14), ((uint8_t)58ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 15), ((uint8_t)63ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 16), ((uint8_t)64ULL));
    GM_ST(uint8_t, ((uint8_t *)&t3 + 17), ((uint8_t)35ULL));
    uint8_t t4 = 0;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 0, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 1, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 2, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 3, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 4, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 5, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 6, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 7, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 8, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 9, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 10, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 11, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 12, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 13, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 14, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 15, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 16, ((uint8_t *)&t2))) t4 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t3) + 17, ((uint8_t *)&t2))) t4 = 1;
    uint8_t t5 = (uint8_t)(t4);
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_word_kb7cdmu(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_word_kb7cdmu F;
    uint8_t gm_l0; /* c */
    uint8_t gm_l1; /* <tmp> */
    uint8_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t t2 = gm_l0;
    gm_l1 = t2;
    uint8_t t3 = gm_l1;
    uint8_t t4 = (((uint8_t)97ULL) <= t3);
    if (t4) {
        uint8_t t5 = gm_l1;
        uint8_t t6 = (t5 <= ((uint8_t)122ULL));
        gm_l7 = t6;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l7;
    if (t7) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint8_t t8 = gm_l0;
        gm_l2 = t8;
        uint8_t t9 = gm_l2;
        uint8_t t10 = (((uint8_t)65ULL) <= t9);
        if (t10) {
            uint8_t t11 = gm_l2;
            uint8_t t12 = (t11 <= ((uint8_t)90ULL));
            gm_l8 = t12;
        } else {
            gm_l8 = ((uint8_t)0);
        }
        uint8_t t13 = gm_l8;
        gm_l6 = t13;
    }
    uint8_t t14 = gm_l6;
    if (t14) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t15 = gm_l0;
        gm_l3 = t15;
        uint8_t t16 = gm_l3;
        uint8_t t17 = (((uint8_t)48ULL) <= t16);
        if (t17) {
            uint8_t t18 = gm_l3;
            uint8_t t19 = (t18 <= ((uint8_t)57ULL));
            gm_l9 = t19;
        } else {
            gm_l9 = ((uint8_t)0);
        }
        uint8_t t20 = gm_l9;
        gm_l5 = t20;
    }
    uint8_t t21 = gm_l5;
    if (t21) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t22 = gm_l0;
        gm_t2abnvcnt53ot t23;
        GM_ST(uint8_t, ((uint8_t *)&t23 + 0), ((uint8_t)95ULL));
        GM_ST(uint8_t, ((uint8_t *)&t23 + 1), ((uint8_t)34ULL));
        GM_ST(uint8_t, ((uint8_t *)&t23 + 2), ((uint8_t)39ULL));
        GM_ST(uint8_t, ((uint8_t *)&t23 + 3), ((uint8_t)96ULL));
        uint8_t t24 = 0;
        if (gm_eqjmccqdb90f(((uint8_t *)&t23) + 0, ((uint8_t *)&t22))) t24 = 1;
        if (gm_eqjmccqdb90f(((uint8_t *)&t23) + 1, ((uint8_t *)&t22))) t24 = 1;
        if (gm_eqjmccqdb90f(((uint8_t *)&t23) + 2, ((uint8_t *)&t22))) t24 = 1;
        if (gm_eqjmccqdb90f(((uint8_t *)&t23) + 3, ((uint8_t *)&t22))) t24 = 1;
        uint8_t t25 = (uint8_t)(t24);
        gm_l4 = t25;
    }
    uint8_t t26 = gm_l4;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_keeps_padding_m0v49h1(gm_b16_8 a0, const void * a1, const void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_keeps_padding_m0v49h1 F;
    gm_b16_8 gm_l0; /* src */
    uint8_t gm_l3; /* op */
    uint64_t gm_l4; /* start */
    uint64_t gm_l5; /* end */
    gm_th2lqbo77pvsc gm_l6; /* above */
    gm_th2lqbo77pvsc gm_l7; /* below */
    gm_b16_8 gm_l8; /* rest */
    gm_b16_8 gm_l9; /* own */
    uint64_t gm_l10; /* own_indent */
    uint64_t gm_l11; /* here */
    uint64_t gm_l12; /* col */
    gm_b16_8 gm_l13; /* line */
    gm_b16_8 gm_l14; /* line */
    GM_STACK_CHECK(&F, 905u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_ss67f0gmfen1m));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(2));
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sm8obe455p2d9));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(2));
        gm_t6j6smj7qoctu t11;
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 0), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t11 + 16), t10);
        uint8_t t12 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 0, ((uint8_t *)&t8))) t12 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t11) + 16, ((uint8_t *)&t8))) t12 = 1;
        uint8_t t13 = (uint8_t)(t12);
        gm_l3 = t13;
    }
    {
        {
            uint8_t t14 = gm_l3;
            uint8_t t15 = (uint8_t)!t14;
            if (!t15) {
                goto gm_lb2;
            }
            gm_b16_8 t16 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 16));
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s39mljh669qgl));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(1));
            uint8_t t18 = (!gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
            if (!t18) {
                goto gm_lb2;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t19 = gm_l0;
    uint64_t t20 = GM_LD(uint64_t, ((uint8_t *)a2));
    uint64_t t21 = gm_f_line_start_pl10jt5(t19, t20);
    gm_l4 = t21;
    gm_b16_8 t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)a2));
    uint64_t t24 = gm_f_line_end_jm825k5(t22, t23);
    gm_l5 = t24;
    {
        memset(&gm_l6, 0, sizeof gm_l6);
    }
    uint64_t t25 = gm_l4;
    uint8_t t26 = (t25 > ((uint64_t)0ULL));
    if (t26) {
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t29 = gm_l4;
        uint64_t x32 = t29;
        uint64_t r30 = (uint64_t)(x32 - ((uint64_t)1ULL)); bool o31 = r30 > x32;
        if (o31) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 187, 45);
        uint64_t t33 = r30;
        uint64_t t34 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t35 = (uintptr_t)t33;
        if (t34 > t35 || t35 > (uintptr_t)t28) gm_trap_slice(t34, t35, t28, gm_srceoep1gquqdsq, 187, 38);
        uint64_t t36 = ((uintptr_t)t33) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t37;
        GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t27 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(t36));
        gm_b16_8 t38 = gm_f_last_line_hk6q5l4(t37);
        GM_ST(uint8_t, (uint8_t *)&gm_l6 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l6 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l6 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l6), t38);
        ((uint8_t *)&gm_l6)[16] = 1;
    }
    {
        memset(&gm_l7, 0, sizeof gm_l7);
    }
    uint64_t t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t41 = (t39 < t40);
    if (t41) {
        void * t42 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t44 = gm_l5;
        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
        if (o46) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 190, 21);
        uint64_t t47 = r45;
        uint64_t t48 = (uintptr_t)t47;
        uint64_t t49 = (uintptr_t)t43;
        if (t48 > t49 || t49 > (uintptr_t)t43) gm_trap_slice(t48, t49, t43, gm_srceoep1gquqdsq, 190, 17);
        uint64_t t50 = ((uintptr_t)t43) - (uintptr_t)t47;
        gm_b16_8 t51;
        GM_ST(void *, (uint8_t *)&t51, (void *)(((uint8_t *)t42 + (uintptr_t)t47 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t51 + 8, (uintptr_t)(t50));
        gm_l8 = t51;
        void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
        gm_b16_8 t54 = gm_l8;
        uint64_t t55 = gm_f_line_end_jm825k5(t54, ((uint64_t)0ULL));
        uint64_t t56 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t57 = (uintptr_t)t55;
        if (t56 > t57 || t57 > (uintptr_t)t53) gm_trap_slice(t56, t57, t53, gm_srceoep1gquqdsq, 191, 17);
        uint64_t t58 = ((uintptr_t)t55) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t59;
        GM_ST(void *, (uint8_t *)&t59, (void *)(((uint8_t *)t52 + (uintptr_t)((uint64_t)0ULL) * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(t58));
        GM_ST(uint8_t, (uint8_t *)&gm_l7 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&gm_l7 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&gm_l7 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&gm_l7), t59);
        ((uint8_t *)&gm_l7)[16] = 1;
    }
    void * t60 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t62 = gm_l4;
    uint64_t t63 = gm_l5;
    uint64_t t64 = (uintptr_t)t62;
    uint64_t t65 = (uintptr_t)t63;
    if (t64 > t65 || t65 > (uintptr_t)t61) gm_trap_slice(t64, t65, t61, gm_srceoep1gquqdsq, 193, 12);
    uint64_t t66 = ((uintptr_t)t63) - (uintptr_t)t62;
    gm_b16_8 t67;
    GM_ST(void *, (uint8_t *)&t67, (void *)(((uint8_t *)t60 + (uintptr_t)t62 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(t66));
    gm_l9 = t67;
    gm_b16_8 t68 = gm_l9;
    uint64_t t69 = gm_f_indent_of_i911gpd(t68);
    gm_l10 = t69;
    gm_b16_8 t70 = gm_l0;
    uint64_t t71 = GM_LD(uint64_t, ((uint8_t *)a2));
    uint64_t t72 = gm_f_column_r91o38o(t70, t71);
    gm_l11 = t72;
    uint64_t t73 = gm_l11;
    uint64_t t74 = gm_l10;
    uint8_t t75 = (t73 > t74);
    if (t75) {
        uint64_t t76 = gm_l11;
        uint64_t t77 = gm_l10;
        uint64_t x80 = t76;
        uint64_t r78 = (uint64_t)(x80 - t77); bool o79 = r78 > x80;
        if (o79) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 196, 36);
        uint64_t t81 = r78;
        gm_l12 = t81;
    } else {
        gm_l12 = ((uint64_t)0ULL);
    }
    {
        {
            uint8_t t82 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
            if (!t82) {
                goto gm_lb4;
            }
            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
            gm_l13 = t83;
            gm_b16_8 t84 = gm_l13;
            uint64_t t85 = gm_l12;
            uint8_t t86 = gm_l3;
            gm_b16_8 t87 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
            uint8_t t88 = gm_f_aligned_with_s024agj(t84, t85, t86, t87);
            if (t88) {
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
            goto gm_lb3;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l7))[16] != 0);
            if (!t89) {
                goto gm_lb6;
            }
            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l7));
            gm_l14 = t90;
            gm_b16_8 t91 = gm_l14;
            uint64_t t92 = gm_l12;
            uint8_t t93 = gm_l3;
            gm_b16_8 t94 = GM_LD(gm_b16_8, (((uint8_t *)a2) + 16));
            uint8_t t95 = gm_f_aligned_with_s024agj(t91, t92, t93, t94);
            if (t95) {
                F.ret = ((uint8_t)1);
                goto gm_fret;
            }
            goto gm_lb5;
        }
gm_lb6:;
    }
gm_lb5:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_keeps_padding_m0v49h1_c(gm_b16_8 a0, gm_t88jm1dgsmkjs a1, gm_t88jm1dgsmkjs a2) { return gm_f_keeps_padding_m0v49h1(a0, &a1, &a2); }
__attribute__((aligned(4))) void gm_f_layout_ufvu3cq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_layout_ufvu3cq F;
    gm_b16_8 gm_l0; /* src */
    gm_b16_8 gm_l1; /* toks */
    uint8_t gm_l3; /* bom */
    uint64_t gm_l4; /* base */
    uint64_t gm_l6; /* prev_end */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    uint8_t gm_l13; /* line_open */
    uint64_t gm_l14; /* nl */
    gm_t8c5h7u09n10a gm_l15; /* prev */
    uint64_t gm_l17; /* cur_base */
    uint64_t gm_l18; /* min_len */
    uint8_t gm_l19; /* cont_next */
    uint8_t gm_l20; /* item_ended */
    uint8_t gm_l21; /* after_lbrace */
    gm_tf5srh4mp4b3i gm_l22; /* line_head */
    uint8_t gm_l23; /* after_chain */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* idx */
    uint8_t gm_l28; /* close_tok */
    uint8_t gm_l29; /* close_brace */
    uint64_t gm_l30; /* k */
    uint8_t gm_l31; /* trailing */
    uint8_t gm_l32; /* first */
    gm_tf5srh4mp4b3i gm_l33; /* head */
    uint64_t gm_l34; /* indent */
    uint64_t gm_l36; /* v */
    uint8_t gm_l38; /* plain_ctx */
    uint8_t gm_l39; /* starts_cont */
    uint8_t gm_l40; /* is_else */
    uint64_t gm_l41; /* h */
    uint8_t gm_l42; /* chain_else */
    uint8_t gm_l43; /* continues */
    gm_tf5srh4mp4b3i gm_l44; /* aligned */
    gm_t2lqu8jsj511d gm_l46; /* v */
    uint64_t gm_l47; /* h */
    uint64_t gm_l48; /* level */
    uint8_t gm_l50; /* lbrace */
    gm_t6j6smj7qoctu gm_l51; /* l */
    gm_b16_8 gm_l52; /* text */
    uint8_t gm_l53; /* prev_ta */
    uint64_t gm_l54; /* p */
    uint64_t gm_l55; /* k */
    uint64_t gm_l57; /* pad */
    uint8_t gm_l58; /* space */
    uint64_t gm_l59; /* p */
    uint8_t gm_l61; /* tight */
    gm_b16_8 gm_l62; /* gap */
    uint64_t gm_l63; /* min_gap */
    uint64_t gm_l64; /* want */
    uint64_t gm_l65; /* have */
    uint8_t gm_l66; /* glued */
    uint64_t gm_l67; /* p */
    void * gm_l68; /* f */
    uint8_t gm_l69; /* brace */
    uint8_t gm_l70; /* chain */
    uint64_t gm_l71; /* h */
    GM_STACK_CHECK(&F, 4122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l72;
    uint8_t gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    uint8_t gm_l77;
    uint64_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    uint8_t gm_l81;
    uint8_t gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint8_t gm_l85;
    uint8_t gm_l86;
    uint8_t gm_l87;
    uint8_t gm_l88;
    uint8_t gm_l89;
    uint64_t gm_l90;
    gm_ttlblounidicj gm_l91;
    uint8_t gm_l92;
    uint8_t gm_l93;
    uint64_t gm_l94;
    uint8_t gm_l95;
    uint8_t gm_l96;
    uint8_t gm_l97;
    uint8_t gm_l98;
    uint8_t gm_l99;
    uint8_t gm_l100;
    uint8_t gm_l101;
    uint8_t gm_l102;
    uint8_t gm_l103;
    uint8_t gm_l104;
    {
        {
            {
                gm_b16_8 t63 = gm_l0;
                gm_b16_8 t64 = gm_l1;
                gm_trqfvmjtt4sij t65;
                gm_f_classify_e96658j((void *)&t65, (void *)NULL, cx, NULL, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t65;
                gm_b16_8 t66 = gm_l0;
                gm_b16_8 t67;
                GM_ST(void *, (uint8_t *)&t67, (void *)(gm_srh29phg8b30r));
                GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(3));
                uint8_t t68 = gm_f_starts_with_6vvt01e(t66, t67);
                gm_l3 = t68;
                uint8_t t69 = gm_l3;
                if (t69) {
                    gm_l4 = ((uint64_t)3ULL);
                } else {
                    gm_l4 = ((uint64_t)0ULL);
                }
                gm_trqfvmjtt4sij t70;
                gm_f_list_f0gjjbh_4((void *)&t70, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_1;
                }
                F.l5 = t70;
                uint64_t t71 = gm_l4;
                gm_l6 = t71;
                gm_l8 = ((uint64_t)0ULL);
                uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                gm_l7 = t72;
                {
                    for (;;) {
                        uint64_t t73 = gm_l8;
                        uint64_t t74 = gm_l7;
                        uint8_t t75 = (t73 < t74);
                        if (!t75) {
                            goto gm_lb2;
                        }
                        {
                            {
                                {
                                    uint64_t t76 = gm_l8;
                                    gm_l9 = t76;
                                    {
                                        void * t77 = GM_LD(void *, ((uint8_t *)&F.l2));
                                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                        uint64_t t79 = gm_l9;
                                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srceoep1gquqdsq, 258, 17);
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t77) + (uintptr_t)t79 * 40), 40);
                                    }
                                    void * t80 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t82 = gm_l6;
                                    uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&F.l10));
                                    uint64_t t84 = (uintptr_t)t82;
                                    uint64_t t85 = (uintptr_t)t83;
                                    if (t84 > t85 || t85 > (uintptr_t)t81) gm_trap_slice(t84, t85, t81, gm_srceoep1gquqdsq, 259, 18);
                                    uint64_t t86 = ((uintptr_t)t83) - (uintptr_t)t82;
                                    gm_b16_8 t87;
                                    GM_ST(void *, (uint8_t *)&t87, (void *)(((uint8_t *)t80 + (uintptr_t)t82 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(t86));
                                    void * t88 = (void *)((uint8_t *)&F.l5);
                                    gm_b0_1 t89 = gm_f_scan_gap_tkq0f9l((void *)NULL, cx, NULL, t87, t88);
                                    if (gm_unw.kind) {
                                        goto gm_ld62_2;
                                    }
                                    {
                                        void * t90 = (void *)((uint8_t *)&F.l5);
                                        uint64_t t91 = gm_l9;
                                        gm_tj63kbqqj2092 t92;
                                        GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 24, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 32, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)0ULL));
                                        GM_ST(uint64_t, ((uint8_t *)&t92 + 8), t91);
                                        gm_b0_1 t93 = gm_f_push_1e500nc_4((void *)NULL, cx, NULL, t90, &t92);
                                        if (gm_unw.kind) {
                                            goto gm_ld62_2;
                                        }
                                    }
                                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                    gm_l6 = t94;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 257, 5);
                            }
gm_lb5:;
                        }
gm_lb4:;
                        uint64_t t95 = gm_l8;
                        uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                        gm_l8 = t96;
                    }
                }
gm_lb2:;
                void * t97 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t99 = gm_l6;
                uint64_t t100 = (uintptr_t)t99;
                uint64_t t101 = (uintptr_t)t98;
                if (t100 > t101 || t101 > (uintptr_t)t98) gm_trap_slice(t100, t101, t98, gm_srceoep1gquqdsq, 263, 14);
                uint64_t t102 = ((uintptr_t)t98) - (uintptr_t)t99;
                gm_b16_8 t103;
                GM_ST(void *, (uint8_t *)&t103, (void *)(((uint8_t *)t97 + (uintptr_t)t99 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(t102));
                void * t104 = (void *)((uint8_t *)&F.l5);
                gm_b0_1 t105 = gm_f_scan_gap_tkq0f9l((void *)NULL, cx, NULL, t103, t104);
                if (gm_unw.kind) {
                    goto gm_ld62_2;
                }
            }
            {
                gm_t4c7ipjj9s3fp t106;
                gm_f_hash_map_ss6fp5u((void *)&t106, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ld62_2;
                }
                F.l11 = t106;
                gm_trqfvmjtt4sij t107;
                gm_f_list_uvfu1k1((void *)&t107, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_3;
                }
                F.l12 = t107;
                uint8_t t108 = gm_l3;
                if (t108) {
                    void * t109 = (void *)((uint8_t *)&F.l12);
                    gm_b16_8 t110;
                    GM_ST(void *, (uint8_t *)&t110, (void *)(gm_srh29phg8b30r));
                    GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(3));
                    gm_b0_1 t111 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t109, t110);
                    if (gm_unw.kind) {
                        goto gm_ld62_3;
                    }
                }
                gm_l13 = ((uint8_t)0);
                gm_l14 = ((uint64_t)0ULL);
                gm_t8c5h7u09n10a t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
                gm_l15 = t112;
                gm_trqfvmjtt4sij t113;
                gm_f_list_g3vmkan_3((void *)&t113, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_3;
                }
                F.l16 = t113;
                gm_l17 = ((uint64_t)0ULL);
                gm_l18 = ((uint64_t)0ULL);
                gm_l19 = ((uint8_t)0);
                gm_l20 = ((uint8_t)0);
                gm_l21 = ((uint8_t)0);
                gm_tf5srh4mp4b3i t114;
                memset(&t114, 0, sizeof t114);
                gm_l22 = t114;
                gm_l23 = ((uint8_t)0);
                gm_l25 = ((uint64_t)0ULL);
                uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                gm_l24 = t115;
                {
                    for (;;) {
                        {
                            uint64_t t116 = gm_l25;
                            uint64_t t117 = gm_l24;
                            uint8_t t118 = (t116 < t117);
                            if (!t118) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        {
                                            {
                                                uint64_t t119 = gm_l25;
                                                gm_l26 = t119;
                                                void * t120 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                uint64_t t122 = gm_l26;
                                                if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srceoep1gquqdsq, 293, 17);
                                                memmove(((uint8_t *)&F.l27), (((uint8_t *)t120) + (uintptr_t)t122 * 40), 40);
                                                gm_tj63kbqqj2092 t123 = GM_LD(gm_tj63kbqqj2092, ((uint8_t *)&F.l27));
                                                uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&t123) + 0));
                                                uint8_t t125 = (uint8_t)((t124 == ((uint8_t)2ULL)));
                                                gm_tj63kbqqj2092 t126;
                                                memset(&t126, 0, sizeof t126);
                                                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)2ULL));
                                                if (t125) {
                                                    uint64_t t127 = gm_l14;
                                                    uint64_t r128; bool o129 = __builtin_add_overflow(t127, ((uint64_t)1ULL), &r128);
                                                    if (o129) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 295, 13);
                                                    uint64_t t130 = r128;
                                                    gm_l14 = t130;
                                                    goto gm_lb9;
                                                }
                                                gm_l28 = ((uint8_t)0);
                                                gm_l29 = ((uint8_t)0);
                                                {
                                                    {
                                                        uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                        uint8_t t132 = (uint8_t)(t131 == ((uint8_t)0ULL));
                                                        if (!t132) {
                                                            goto gm_lb13;
                                                        }
                                                        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                        gm_l30 = t133;
                                                        void * t134 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                        uint64_t t136 = gm_l30;
                                                        if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srceoep1gquqdsq, 301, 25);
                                                        uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t134) + (uintptr_t)t136 * 40) + 35));
                                                        gm_l28 = t137;
                                                        uint8_t t138 = gm_l28;
                                                        if (t138) {
                                                            void * t139 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                            uint64_t t141 = gm_l30;
                                                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srceoep1gquqdsq, 302, 41);
                                                            gm_b16_8 t142 = GM_LD(gm_b16_8, ((((uint8_t *)t139) + (uintptr_t)t141 * 40) + 16));
                                                            gm_b16_8 t143;
                                                            GM_ST(void *, (uint8_t *)&t143, (void *)(gm_s2cuflhqkkuaq));
                                                            GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(1));
                                                            uint8_t t144 = (gm_eq0iqiubfm7e(((uint8_t *)&t142), ((uint8_t *)&t143)));
                                                            gm_l73 = t144;
                                                        } else {
                                                            gm_l73 = ((uint8_t)0);
                                                        }
                                                        uint8_t t145 = gm_l73;
                                                        gm_l29 = t145;
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                }
gm_lb12:;
                                                uint8_t t146 = gm_l13;
                                                if (t146) {
                                                    uint64_t t147 = gm_l14;
                                                    uint8_t t148 = ((t147 == ((uint64_t)0ULL)));
                                                    gm_l75 = t148;
                                                } else {
                                                    gm_l75 = ((uint8_t)0);
                                                }
                                                uint8_t t149 = gm_l75;
                                                if (t149) {
                                                    {
                                                        {
                                                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)3ULL));
                                                            if (!t151) {
                                                                goto gm_lb15;
                                                            }
                                                            gm_l76 = ((uint8_t)1);
                                                            goto gm_lb14;
                                                        }
gm_lb15:;
                                                        {
                                                            gm_l76 = ((uint8_t)0);
                                                            goto gm_lb14;
                                                        }
gm_lb16:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 304, 47);
                                                    }
gm_lb14:;
                                                    uint8_t t152 = gm_l76;
                                                    gm_l74 = t152;
                                                } else {
                                                    gm_l74 = ((uint8_t)0);
                                                }
                                            }
                                            {
                                                uint8_t t153 = gm_l74;
                                                gm_l31 = t153;
                                                {
                                                    {
                                                        uint64_t t154 = gm_l14;
                                                        uint8_t t155 = (t154 > ((uint64_t)0ULL));
                                                        if (!t155) {
                                                            goto gm_lb18;
                                                        }
                                                        uint8_t t156 = gm_l13;
                                                        if (!t156) {
                                                            goto gm_lb18;
                                                        }
                                                        void * t157 = (void *)((uint8_t *)&F.l12);
                                                        gm_b0_1 t158 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t157, ((uint8_t)10ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_ld62_4;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t159 = gm_l14;
                                                                uint8_t t160 = (t159 >= ((uint64_t)2ULL));
                                                                if (!t160) {
                                                                    goto gm_lb20;
                                                                }
                                                                uint8_t t161 = gm_l21;
                                                                uint8_t t162 = (uint8_t)!t161;
                                                                if (!t162) {
                                                                    goto gm_lb20;
                                                                }
                                                                uint8_t t163 = gm_l29;
                                                                uint8_t t164 = (uint8_t)!t163;
                                                                if (!t164) {
                                                                    goto gm_lb20;
                                                                }
                                                                void * t165 = (void *)((uint8_t *)&F.l12);
                                                                gm_b0_1 t166 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t165, ((uint8_t)10ULL));
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld62_4;
                                                                }
                                                                goto gm_lb19;
                                                            }
gm_lb20:;
                                                        }
gm_lb19:;
                                                        gm_l13 = ((uint8_t)0);
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                gm_l14 = ((uint64_t)0ULL);
                                                uint8_t t167 = gm_l13;
                                                uint8_t t168 = (uint8_t)!t167;
                                                gm_l32 = t168;
                                                uint8_t t169 = gm_l32;
                                                if (t169) {
                                                    gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                                                    uint64_t t172 = gm_l26;
                                                    gm_tf5srh4mp4b3i t173 = gm_f_next_tok_qap88op(t171, t172);
                                                    gm_l33 = t173;
                                                    gm_tf5srh4mp4b3i t174 = gm_l33;
                                                    gm_l22 = t174;
                                                    gm_l34 = ((uint64_t)0ULL);
                                                    uint8_t t175 = gm_l28;
                                                    if (t175) {
                                                        void * t176 = (void *)((uint8_t *)&F.l16);
                                                        gm_f_pop_f3uajlg_3((void *)&F.l35, t176);
                                                        gm_l23 = ((uint8_t)0);
                                                        gm_l36 = ((uint64_t)0ULL);
                                                        {
                                                            {
                                                                uint8_t t177 = (uint8_t)((((uint8_t *)&F.l35))[48] != 0);
                                                                if (!t177) {
                                                                    goto gm_lb22;
                                                                }
                                                                memmove(((uint8_t *)&F.l37), ((uint8_t *)&F.l35), 48);
                                                                uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&F.l37) + 40));
                                                                if (t178) {
                                                                    uint8_t t179 = gm_l29;
                                                                    gm_l77 = t179;
                                                                } else {
                                                                    gm_l77 = ((uint8_t)0);
                                                                }
                                                                uint8_t t180 = gm_l77;
                                                                gm_l23 = t180;
                                                                uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&F.l37));
                                                                gm_l36 = t181;
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                        }
gm_lb21:;
                                                        uint64_t t182 = gm_l36;
                                                        gm_l17 = t182;
                                                        uint64_t t183 = gm_l36;
                                                        uint64_t r184; bool o185 = __builtin_mul_overflow(t183, ((uint64_t)4ULL), &r184);
                                                        if (o185) gm_trap("integer overflow in `*`", gm_srceoep1gquqdsq, 325, 26);
                                                        uint64_t t186 = r184;
                                                        gm_l34 = t186;
                                                    } else {
                                                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t188 = (t187 > ((uint64_t)0ULL));
                                                        if (t188) {
                                                            void * t189 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x194 = t191;
                                                            uint64_t r192 = (uint64_t)(x194 - ((uint64_t)1ULL)); bool o193 = r192 > x194;
                                                            if (o193) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 327, 54);
                                                            uint64_t t195 = r192;
                                                            if ((uintptr_t)t195 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t195, t190, gm_srceoep1gquqdsq, 327, 48);
                                                            uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)t189) + (uintptr_t)t195 * 48));
                                                            uint64_t r197; bool o198 = __builtin_add_overflow(t196, ((uint64_t)1ULL), &r197);
                                                            if (o198) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 327, 48);
                                                            uint64_t t199 = r197;
                                                            gm_l78 = t199;
                                                        } else {
                                                            gm_l78 = ((uint64_t)0ULL);
                                                        }
                                                        uint64_t t200 = gm_l78;
                                                        gm_l17 = t200;
                                                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t202 = ((t201 == ((uint64_t)0ULL)));
                                                        if (t202) {
                                                            gm_l79 = ((uint8_t)1);
                                                        } else {
                                                            void * t203 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x208 = t205;
                                                            uint64_t r206 = (uint64_t)(x208 - ((uint64_t)1ULL)); bool o207 = r206 > x208;
                                                            if (o207) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 328, 54);
                                                            uint64_t t209 = r206;
                                                            if ((uintptr_t)t209 >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)t209, t204, gm_srceoep1gquqdsq, 328, 48);
                                                            uint8_t t210 = GM_LD(uint8_t, ((((uint8_t *)t203) + (uintptr_t)t209 * 48) + 8));
                                                            gm_l79 = t210;
                                                        }
                                                        uint8_t t211 = gm_l79;
                                                        gm_l38 = t211;
                                                        gm_l39 = ((uint8_t)0);
                                                        gm_l40 = ((uint8_t)0);
                                                        {
                                                            {
                                                                uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                                                                if (!t212) {
                                                                    goto gm_lb24;
                                                                }
                                                                uint64_t t213 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                                gm_l41 = t213;
                                                                void * t214 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t216 = gm_l41;
                                                                if ((uintptr_t)t216 >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)t216, t215, gm_srceoep1gquqdsq, 332, 35);
                                                                gm_b16_8 t217 = GM_LD(gm_b16_8, ((((uint8_t *)t214) + (uintptr_t)t216 * 40) + 16));
                                                                gm_b16_8 t218;
                                                                GM_ST(void *, (uint8_t *)&t218, (void *)(gm_s920dpvvv6cej));
                                                                GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(3));
                                                                gm_b16_8 t219;
                                                                GM_ST(void *, (uint8_t *)&t219, (void *)(gm_spi47lg4tr80j));
                                                                GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(2));
                                                                gm_b16_8 t220;
                                                                GM_ST(void *, (uint8_t *)&t220, (void *)(gm_s9es2tos1bhfp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(4));
                                                                gm_tfeab279c16rr t221;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 0), t218);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 16), t219);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 32), t220);
                                                                uint8_t t222 = 0;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 0, ((uint8_t *)&t217))) t222 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 16, ((uint8_t *)&t217))) t222 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 32, ((uint8_t *)&t217))) t222 = 1;
                                                                uint8_t t223 = (uint8_t)(t222);
                                                                if (t223) {
                                                                    gm_l80 = ((uint8_t)1);
                                                                } else {
                                                                    gm_b16_8 t224 = gm_l0;
                                                                    void * t225 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                    uint64_t t227 = gm_l41;
                                                                    if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srceoep1gquqdsq, 333, 52);
                                                                    uint8_t t228 = gm_f_continues_with_name_ejtvq2k(t224, &(*(gm_t88jm1dgsmkjs *)(((uint8_t *)t225) + (uintptr_t)t227 * 40)));
                                                                    if (t228) {
                                                                        gm_l82 = ((uint8_t)1);
                                                                    } else {
                                                                        void * t229 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                        uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                        uint64_t t231 = gm_l41;
                                                                        if ((uintptr_t)t231 >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)t231, t230, gm_srceoep1gquqdsq, 333, 86);
                                                                        uint8_t t232 = gm_f_starts_with_operator_e41epnv(&(*(gm_t88jm1dgsmkjs *)(((uint8_t *)t229) + (uintptr_t)t231 * 40)));
                                                                        gm_l82 = t232;
                                                                    }
                                                                    uint8_t t233 = gm_l82;
                                                                    if (t233) {
                                                                        uint8_t t234 = gm_l20;
                                                                        uint8_t t235 = (uint8_t)!t234;
                                                                        gm_l81 = t235;
                                                                    } else {
                                                                        gm_l81 = ((uint8_t)0);
                                                                    }
                                                                    uint8_t t236 = gm_l81;
                                                                    gm_l80 = t236;
                                                                }
                                                                uint8_t t237 = gm_l80;
                                                                gm_l39 = t237;
                                                                void * t238 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t240 = gm_l41;
                                                                if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_srceoep1gquqdsq, 334, 31);
                                                                gm_b16_8 t241 = GM_LD(gm_b16_8, ((((uint8_t *)t238) + (uintptr_t)t240 * 40) + 16));
                                                                gm_b16_8 t242;
                                                                GM_ST(void *, (uint8_t *)&t242, (void *)(gm_s9es2tos1bhfp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(4));
                                                                uint8_t t243 = (gm_eq0iqiubfm7e(((uint8_t *)&t241), ((uint8_t *)&t242)));
                                                                gm_l40 = t243;
                                                                goto gm_lb23;
                                                            }
gm_lb24:;
                                                        }
gm_lb23:;
                                                        uint8_t t244 = gm_l23;
                                                        if (t244) {
                                                            {
                                                                {
                                                                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)0ULL));
                                                                    if (!t246) {
                                                                        goto gm_lb26;
                                                                    }
                                                                    gm_l85 = ((uint8_t)1);
                                                                    goto gm_lb25;
                                                                }
gm_lb26:;
                                                                {
                                                                    gm_l85 = ((uint8_t)0);
                                                                    goto gm_lb25;
                                                                }
gm_lb27:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 336, 47);
                                                            }
gm_lb25:;
                                                            uint8_t t247 = gm_l85;
                                                            gm_l84 = t247;
                                                        } else {
                                                            gm_l84 = ((uint8_t)0);
                                                        }
                                                        uint8_t t248 = gm_l84;
                                                        if (t248) {
                                                            uint8_t t249 = gm_l40;
                                                            gm_l83 = t249;
                                                        } else {
                                                            gm_l83 = ((uint8_t)0);
                                                        }
                                                        uint8_t t250 = gm_l83;
                                                        gm_l42 = t250;
                                                        uint8_t t251 = gm_l38;
                                                        if (t251) {
                                                            uint8_t t252 = gm_l42;
                                                            uint8_t t253 = (uint8_t)!t252;
                                                            gm_l88 = t253;
                                                        } else {
                                                            gm_l88 = ((uint8_t)0);
                                                        }
                                                        uint8_t t254 = gm_l88;
                                                        if (t254) {
                                                            uint8_t t255 = gm_l21;
                                                            uint8_t t256 = (uint8_t)!t255;
                                                            gm_l87 = t256;
                                                        } else {
                                                            gm_l87 = ((uint8_t)0);
                                                        }
                                                        uint8_t t257 = gm_l87;
                                                        if (t257) {
                                                            uint8_t t258 = gm_l19;
                                                            if (t258) {
                                                                gm_l89 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t259 = gm_l39;
                                                                gm_l89 = t259;
                                                            }
                                                            uint8_t t260 = gm_l89;
                                                            gm_l86 = t260;
                                                        } else {
                                                            gm_l86 = ((uint8_t)0);
                                                        }
                                                        uint8_t t261 = gm_l86;
                                                        gm_l43 = t261;
                                                        gm_tf5srh4mp4b3i t262;
                                                        memset(&t262, 0, sizeof t262);
                                                        gm_l44 = t262;
                                                        uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t264 = (t263 > ((uint64_t)0ULL));
                                                        if (t264) {
                                                            void * t265 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x270 = t267;
                                                            uint64_t r268 = (uint64_t)(x270 - ((uint64_t)1ULL)); bool o269 = r268 > x270;
                                                            if (o269) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 342, 32);
                                                            uint64_t t271 = r268;
                                                            if ((uintptr_t)t271 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t271, t266, gm_srceoep1gquqdsq, 342, 26);
                                                            memmove(((uint8_t *)&F.l45), (((uint8_t *)t265) + (uintptr_t)t271 * 48), 48);
                                                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l45) + 9));
                                                            if (t272) {
                                                                {
                                                                    {
                                                                        uint8_t t273 = (uint8_t)(((((uint8_t *)&F.l45) + 16))[16] != 0);
                                                                        if (!t273) {
                                                                            goto gm_lb29;
                                                                        }
                                                                        gm_t2lqu8jsj511d t274 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)&F.l45) + 16));
                                                                        gm_l46 = t274;
                                                                        {
                                                                            {
                                                                                uint8_t t275 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                                                                                if (!t275) {
                                                                                    goto gm_lb31;
                                                                                }
                                                                                uint64_t t276 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                                                gm_l47 = t276;
                                                                                gm_b16_8 t277 = gm_l0;
                                                                                void * t278 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                uint64_t t280 = gm_l47;
                                                                                if ((uintptr_t)t280 >= (uintptr_t)(t279)) gm_trap_index((uintptr_t)t280, t279, gm_srceoep1gquqdsq, 346, 48);
                                                                                uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)t278) + (uintptr_t)t280 * 40));
                                                                                uint64_t t282 = gm_f_column_r91o38o(t277, t281);
                                                                                uint64_t t283 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                                                                                uint8_t t284 = ((t282 == t283));
                                                                                if (t284) {
                                                                                    uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                                                    gm_tf5srh4mp4b3i t286;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t286 + 9, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t286 + 10, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t286 + 12, 0);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t286), t285);
                                                                                    ((uint8_t *)&t286)[8] = 1;
                                                                                    gm_l44 = t286;
                                                                                }
                                                                                goto gm_lb30;
                                                                            }
gm_lb31:;
                                                                        }
gm_lb30:;
                                                                        goto gm_lb28;
                                                                    }
gm_lb29:;
                                                                }
gm_lb28:;
                                                            }
                                                        }
                                                        uint64_t t287 = gm_l17;
                                                        gm_l48 = t287;
                                                        uint8_t t288 = gm_l43;
                                                        if (t288) {
                                                            uint64_t t289 = gm_l48;
                                                            uint64_t r290; bool o291 = __builtin_add_overflow(t289, ((uint64_t)1ULL), &r290);
                                                            if (o291) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 352, 32);
                                                            uint64_t t292 = r290;
                                                            gm_l48 = t292;
                                                        }
                                                        uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l44))[8] != 0);
                                                        if (t293) {
                                                            uint64_t t294 = GM_LD(uint64_t, ((uint8_t *)&gm_l44));
                                                            gm_l90 = t294;
                                                        } else {
                                                            uint64_t t295 = gm_l48;
                                                            uint64_t r296; bool o297 = __builtin_mul_overflow(t295, ((uint64_t)4ULL), &r296);
                                                            if (o297) gm_trap("integer overflow in `*`", gm_srceoep1gquqdsq, 353, 37);
                                                            uint64_t t298 = r296;
                                                            gm_l90 = t298;
                                                        }
                                                        uint64_t t299 = gm_l90;
                                                        gm_l34 = t299;
                                                    }
                                                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                    gm_l18 = t300;
                                                    void * t301 = (void *)((uint8_t *)&F.l12);
                                                    uint64_t t302 = gm_l34;
                                                    gm_b0_1 t303 = gm_f_push_spaces_732bua4((void *)NULL, cx, NULL, t301, t302);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld62_4;
                                                    }
                                                    gm_l13 = ((uint8_t)1);
                                                    gm_t8c5h7u09n10a t304;
                                                    GM_ST(uint8_t, (uint8_t *)&t304 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t304 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t304 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)0ULL));
                                                    gm_l15 = t304;
                                                } else {
                                                    uint8_t t305 = gm_l28;
                                                    if (t305) {
                                                        {
                                                            {
                                                                {
                                                                    void * t306 = (void *)((uint8_t *)&F.l16);
                                                                    gm_f_pop_f3uajlg_3((void *)&gm_l91, t306);
                                                                }
                                                                uint8_t t307 = (uint8_t)((((uint8_t *)&gm_l91))[48] != 0);
                                                                if (!t307) {
                                                                    goto gm_lb33;
                                                                }
                                                                {
                                                                    memmove(((uint8_t *)&F.l49), ((uint8_t *)&gm_l91), 48);
                                                                }
                                                                uint8_t t308 = GM_LD(uint8_t, (((uint8_t *)&F.l49) + 40));
                                                                if (t308) {
                                                                    uint8_t t309 = gm_l29;
                                                                    gm_l92 = t309;
                                                                } else {
                                                                    gm_l92 = ((uint8_t)0);
                                                                }
                                                                uint8_t t310 = gm_l92;
                                                                gm_l23 = t310;
                                                                uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                uint64_t t312 = gm_l18;
                                                                uint8_t t313 = (t311 < t312);
                                                                if (t313) {
                                                                    uint64_t t314 = GM_LD(uint64_t, ((uint8_t *)&F.l49));
                                                                    gm_l17 = t314;
                                                                    uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                    gm_l18 = t315;
                                                                }
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                        }
gm_lb32:;
                                                    }
                                                }
                                            }
                                            {
                                                gm_l50 = ((uint8_t)0);
                                                {
                                                    {
                                                        {
                                                            uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t317 = (uint8_t)(t316 == ((uint8_t)2ULL));
                                                            if (!t317) {
                                                                goto gm_lb35;
                                                            }
                                                            goto gm_lb34;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t319 = (uint8_t)(t318 == ((uint8_t)1ULL));
                                                            if (!t319) {
                                                                goto gm_lb36;
                                                            }
                                                            void * t320 = (void *)((uint8_t *)&F.l12);
                                                            gm_b0_1 t321 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t320, ((uint8_t)59ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t322;
                                                            GM_ST(uint8_t, (uint8_t *)&t322 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t322 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t322 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t322;
                                                            gm_l19 = ((uint8_t)0);
                                                            gm_l20 = ((uint8_t)1);
                                                            goto gm_lb34;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t324 = (uint8_t)(t323 == ((uint8_t)3ULL));
                                                            if (!t324) {
                                                                goto gm_lb37;
                                                            }
                                                            memmove(((uint8_t *)&gm_l51), (((uint8_t *)&F.l27) + 8), 32);
                                                            uint8_t t325 = gm_l32;
                                                            uint8_t t326 = (uint8_t)!t325;
                                                            if (t326) {
                                                                {
                                                                    {
                                                                        uint64_t t327 = GM_LD(uint64_t, ((((uint8_t *)&gm_l51) + 16) + 8));
                                                                        uint8_t t328 = (t327 > ((uint64_t)0ULL));
                                                                        if (!t328) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_b16_8 t329 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
                                                                        uint8_t t330 = gm_f_only_spaces_bvta5sq(t329);
                                                                        if (!t330) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        void * t331 = (void *)((uint8_t *)&F.l12);
                                                                        gm_b16_8 t332 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
                                                                        gm_b0_1 t333 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t331, t332);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld62_4;
                                                                        }
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                    void * t334 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b0_1 t335 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t334, ((uint8_t)32ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
gm_lb38:;
                                                            }
                                                            void * t336 = (void *)((uint8_t *)&F.l12);
                                                            gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                                            gm_b0_1 t338 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t336, t337);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t339;
                                                            GM_ST(uint8_t, (uint8_t *)&t339 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t339 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t339 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t339 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t339 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t339;
                                                            goto gm_lb34;
                                                        }
gm_lb37:;
                                                        {
                                                            uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t341 = (uint8_t)(t340 == ((uint8_t)4ULL));
                                                            if (!t341) {
                                                                goto gm_lb40;
                                                            }
                                                            gm_b16_8 t342 = GM_LD(gm_b16_8, (((uint8_t *)&F.l27) + 8));
                                                            gm_l52 = t342;
                                                            gm_l53 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)1ULL));
                                                                    if (!t344) {
                                                                        goto gm_lb42;
                                                                    }
                                                                    uint64_t t345 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                    gm_l54 = t345;
                                                                    void * t346 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                    uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                    uint64_t t348 = gm_l54;
                                                                    if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srceoep1gquqdsq, 390, 47);
                                                                    uint8_t t349 = GM_LD(uint8_t, ((((uint8_t *)t346) + (uintptr_t)t348 * 40) + 33));
                                                                    gm_l53 = t349;
                                                                    goto gm_lb41;
                                                                }
gm_lb42:;
                                                            }
gm_lb41:;
                                                            {
                                                                {
                                                                    uint8_t t350 = gm_l32;
                                                                    uint8_t t351 = (uint8_t)!t350;
                                                                    if (!t351) {
                                                                        goto gm_lb44;
                                                                    }
                                                                    uint8_t t352 = gm_l53;
                                                                    uint8_t t353 = (uint8_t)!t352;
                                                                    if (!t353) {
                                                                        goto gm_lb44;
                                                                    }
                                                                    void * t354 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b0_1 t355 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t354, ((uint8_t)32ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                    goto gm_lb43;
                                                                }
gm_lb44:;
                                                            }
gm_lb43:;
                                                            void * t356 = (void *)((uint8_t *)&F.l12);
                                                            gm_b16_8 t357 = gm_l52;
                                                            gm_b16_8 t358;
                                                            GM_ST(void *, (uint8_t *)&t358, (void *)(gm_skmt2kt2p7v0u));
                                                            GM_ST(uintptr_t, (uint8_t *)&t358 + 8, (uintptr_t)(2));
                                                            gm_b16_8 t359;
                                                            GM_ST(void *, (uint8_t *)&t359, (void *)(gm_so514oj5nbhcu));
                                                            GM_ST(uintptr_t, (uint8_t *)&t359 + 8, (uintptr_t)(1));
                                                            gm_b0_1 t360 = gm_f_replace_lf6hcmn((void *)NULL, cx, NULL, t356, t357, t358, t359);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t361;
                                                            GM_ST(uint8_t, (uint8_t *)&t361 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t361 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t361 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t361 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t361 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t361;
                                                            goto gm_lb34;
                                                        }
gm_lb40:;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                                uint8_t t363 = (uint8_t)(t362 == ((uint8_t)0ULL));
                                                                if (!t363) {
                                                                    goto gm_lb45;
                                                                }
                                                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                                gm_l55 = t364;
                                                                void * t365 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t367 = gm_l55;
                                                                if ((uintptr_t)t367 >= (uintptr_t)(t366)) gm_trap_index((uintptr_t)t367, t366, gm_srceoep1gquqdsq, 397, 25);
                                                                memmove(((uint8_t *)&F.l56), (((uint8_t *)t365) + (uintptr_t)t367 * 40), 40);
                                                                gm_l57 = ((uint64_t)1ULL);
                                                                gm_l58 = ((uint8_t)0);
                                                                {
                                                                    {
                                                                        uint8_t t368 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t369 = (uint8_t)(t368 == ((uint8_t)0ULL));
                                                                        if (!t369) {
                                                                            goto gm_lb47;
                                                                        }
                                                                        goto gm_lb46;
                                                                    }
gm_lb47:;
                                                                    {
                                                                        uint8_t t370 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t371 = (uint8_t)(t370 == ((uint8_t)1ULL));
                                                                        if (!t371) {
                                                                            goto gm_lb48;
                                                                        }
                                                                        uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                        gm_l59 = t372;
                                                                        {
                                                                            void * t373 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint64_t t375 = gm_l59;
                                                                            if ((uintptr_t)t375 >= (uintptr_t)(t374)) gm_trap_index((uintptr_t)t375, t374, gm_srceoep1gquqdsq, 403, 34);
                                                                            memmove(((uint8_t *)&F.l60), (((uint8_t *)t373) + (uintptr_t)t375 * 40), 40);
                                                                        }
                                                                        uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)&F.l60) + 33));
                                                                        if (t376) {
                                                                            gm_l93 = ((uint8_t)1);
                                                                        } else {
                                                                            uint8_t t377 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 32));
                                                                            gm_l93 = t377;
                                                                        }
                                                                        uint8_t t378 = gm_l93;
                                                                        gm_l61 = t378;
                                                                        void * t379 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                        uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                        uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l60) + 8));
                                                                        uint64_t t382 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                        uint64_t t383 = (uintptr_t)t381;
                                                                        uint64_t t384 = (uintptr_t)t382;
                                                                        if (t383 > t384 || t384 > (uintptr_t)t380) gm_trap_slice(t383, t384, t380, gm_srceoep1gquqdsq, 405, 32);
                                                                        uint64_t t385 = ((uintptr_t)t382) - (uintptr_t)t381;
                                                                        gm_b16_8 t386;
                                                                        GM_ST(void *, (uint8_t *)&t386, (void *)(((uint8_t *)t379 + (uintptr_t)t381 * 1)));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t386 + 8, (uintptr_t)(t385));
                                                                        gm_l62 = t386;
                                                                        {
                                                                            gm_b16_8 t387 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                            gm_b16_8 t388;
                                                                            GM_ST(void *, (uint8_t *)&t388, (void *)(gm_ss67f0gmfen1m));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t388 + 8, (uintptr_t)(2));
                                                                            gm_b16_8 t389;
                                                                            GM_ST(void *, (uint8_t *)&t389, (void *)(gm_sm8obe455p2d9));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t389 + 8, (uintptr_t)(2));
                                                                            gm_t6j6smj7qoctu t390;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t390 + 0), t388);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t390 + 16), t389);
                                                                            uint8_t t391 = 0;
                                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t390) + 0, ((uint8_t *)&t387))) t391 = 1;
                                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t390) + 16, ((uint8_t *)&t387))) t391 = 1;
                                                                            uint8_t t392 = (uint8_t)(t391);
                                                                            if (t392) {
                                                                                gm_l63 = ((uint64_t)1ULL);
                                                                            } else {
                                                                                gm_l63 = ((uint64_t)2ULL);
                                                                            }
                                                                        }
                                                                        {
                                                                            {
                                                                                uint8_t t393 = gm_l61;
                                                                                uint8_t t394 = (uint8_t)!t393;
                                                                                if (!t394) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                uint64_t t395 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                                uint64_t t396 = gm_l63;
                                                                                uint8_t t397 = (t395 >= t396);
                                                                                if (!t397) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                gm_b16_8 t398 = gm_l62;
                                                                                uint8_t t399 = gm_f_only_spaces_bvta5sq(t398);
                                                                                if (!t399) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                {
                                                                                    gm_b16_8 t400 = gm_l0;
                                                                                    uint8_t t401 = gm_f_keeps_padding_m0v49h1(t400, &(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l60)), &(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l56)));
                                                                                    if (!t401) {
                                                                                        goto gm_lb50;
                                                                                    }
                                                                                }
                                                                                void * t402 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                gm_b16_8 t404 = gm_l0;
                                                                                uint64_t t405 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                uint64_t t406 = gm_f_line_start_pl10jt5(t404, t405);
                                                                                uint64_t t407 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                uint64_t t408 = (uintptr_t)t406;
                                                                                uint64_t t409 = (uintptr_t)t407;
                                                                                if (t408 > t409 || t409 > (uintptr_t)t403) gm_trap_slice(t408, t409, t403, gm_srceoep1gquqdsq, 413, 53);
                                                                                uint64_t t410 = ((uintptr_t)t407) - (uintptr_t)t406;
                                                                                gm_b16_8 t411;
                                                                                GM_ST(void *, (uint8_t *)&t411, (void *)(((uint8_t *)t402 + (uintptr_t)t406 * 1)));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t411 + 8, (uintptr_t)(t410));
                                                                                uint64_t t412 = gm_f_relative_column_ctuu0pd(t411);
                                                                                gm_l64 = t412;
                                                                                gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                                                gm_b16_8 t414 = GM_LD(gm_b16_8, ((uint8_t *)&t413));
                                                                                gm_b16_8 t415 = gm_f_last_line_hk6q5l4(t414);
                                                                                uint64_t t416 = gm_f_relative_column_ctuu0pd(t415);
                                                                                gm_l65 = t416;
                                                                                uint64_t t417 = gm_l64;
                                                                                uint64_t t418 = gm_l65;
                                                                                uint8_t t419 = (t417 > t418);
                                                                                if (t419) {
                                                                                    uint64_t t420 = gm_l64;
                                                                                    uint64_t t421 = gm_l65;
                                                                                    uint64_t x424 = t420;
                                                                                    uint64_t r422 = (uint64_t)(x424 - t421); bool o423 = r422 > x424;
                                                                                    if (o423) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 415, 53);
                                                                                    uint64_t t425 = r422;
                                                                                    gm_l94 = t425;
                                                                                } else {
                                                                                    gm_l94 = ((uint64_t)1ULL);
                                                                                }
                                                                                uint64_t t426 = gm_l94;
                                                                                gm_l57 = t426;
                                                                                goto gm_lb49;
                                                                            }
gm_lb50:;
                                                                        }
gm_lb49:;
                                                                        uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                        uint8_t t428 = ((t427 == ((uint64_t)0ULL)));
                                                                        if (t428) {
                                                                            void * t429 = GM_LD(void *, (((uint8_t *)&F.l60) + 16));
                                                                            uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 16) + 8));
                                                                            uint64_t t431 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 16) + 8));
                                                                            uint64_t x434 = t431;
                                                                            uint64_t r432 = (uint64_t)(x434 - ((uint64_t)1ULL)); bool o433 = r432 > x434;
                                                                            if (o433) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 418, 70);
                                                                            uint64_t t435 = r432;
                                                                            if ((uintptr_t)t435 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t435, t430, gm_srceoep1gquqdsq, 418, 59);
                                                                            uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)t429) + (uintptr_t)t435 * 1));
                                                                            uint8_t t437 = gm_f_is_word_kb7cdmu(t436);
                                                                            gm_l96 = t437;
                                                                        } else {
                                                                            gm_l96 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t438 = gm_l96;
                                                                        if (t438) {
                                                                            void * t439 = GM_LD(void *, (((uint8_t *)&F.l56) + 16));
                                                                            uint64_t t440 = GM_LD(uint64_t, ((((uint8_t *)&F.l56) + 16) + 8));
                                                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t440)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t440, gm_srceoep1gquqdsq, 418, 103);
                                                                            uint8_t t441 = GM_LD(uint8_t, (((uint8_t *)t439) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                                            uint8_t t442 = gm_f_is_word_kb7cdmu(t441);
                                                                            gm_l95 = t442;
                                                                        } else {
                                                                            gm_l95 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t443 = gm_l95;
                                                                        gm_l66 = t443;
                                                                        uint8_t t444 = gm_l66;
                                                                        uint8_t t445 = (uint8_t)!t444;
                                                                        if (t445) {
                                                                            uint8_t t446 = gm_l61;
                                                                            uint8_t t447 = (uint8_t)!t446;
                                                                            if (t447) {
                                                                                gm_l99 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t448 = GM_LD(gm_b16_8, (((uint8_t *)&F.l60) + 16));
                                                                                gm_b16_8 t449 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                                void * t450 = (void *)((uint8_t *)&F.l11);
                                                                                uint8_t t451 = gm_f_would_merge_44g1m96((void *)NULL, cx, NULL, t448, t449, t450);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ld62_4;
                                                                                }
                                                                                gm_l99 = t451;
                                                                            }
                                                                            uint8_t t452 = gm_l99;
                                                                            if (t452) {
                                                                                gm_l98 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t453 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                                                gm_b16_8 t454 = GM_LD(gm_b16_8, ((uint8_t *)&t453));
                                                                                gm_b16_8 t455 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                                uint8_t t456 = gm_f_merges_with_tail_ijmh3nm((void *)NULL, cx, NULL, t454, t455);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ld62_4;
                                                                                }
                                                                                gm_l98 = t456;
                                                                            }
                                                                            uint8_t t457 = gm_l98;
                                                                            gm_l97 = t457;
                                                                        } else {
                                                                            gm_l97 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t458 = gm_l97;
                                                                        gm_l58 = t458;
                                                                        goto gm_lb46;
                                                                    }
gm_lb48:;
                                                                    {
                                                                        uint8_t t459 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t460 = (uint8_t)(t459 == ((uint8_t)2ULL));
                                                                        if (!t460) {
                                                                            goto gm_lb51;
                                                                        }
                                                                        uint8_t t461 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 32));
                                                                        uint8_t t462 = (uint8_t)!t461;
                                                                        gm_l58 = t462;
                                                                        goto gm_lb46;
                                                                    }
gm_lb51:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 400, 17);
                                                                }
gm_lb46:;
                                                            }
                                                            {
                                                                uint8_t t463 = gm_l58;
                                                                if (t463) {
                                                                    void * t464 = (void *)((uint8_t *)&F.l12);
                                                                    uint64_t t465 = gm_l57;
                                                                    gm_b0_1 t466 = gm_f_push_spaces_732bua4((void *)NULL, cx, NULL, t464, t465);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t467 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t468 = (uint8_t)(t467 == ((uint8_t)1ULL));
                                                                        if (!t468) {
                                                                            goto gm_lb53;
                                                                        }
                                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                        gm_l67 = t469;
                                                                        uint64_t t470 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                        uint8_t t471 = (t470 > ((uint64_t)0ULL));
                                                                        if (t471) {
                                                                            void * t472 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                                            uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                            uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                            uint64_t x477 = t474;
                                                                            uint64_t r475 = (uint64_t)(x477 - ((uint64_t)1ULL)); bool o476 = r475 > x477;
                                                                            if (o476) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 426, 37);
                                                                            uint64_t t478 = r475;
                                                                            if ((uintptr_t)t478 >= (uintptr_t)(t473)) gm_trap_index((uintptr_t)t478, t473, gm_srceoep1gquqdsq, 426, 31);
                                                                            void * t479 = (void *)(((uint8_t *)t472) + (uintptr_t)t478 * 48);
                                                                            gm_l68 = t479;
                                                                            {
                                                                                {
                                                                                    void * t480 = gm_l68;
                                                                                    uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)t480) + 9));
                                                                                    if (!t481) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t482 = gm_l68;
                                                                                    {
                                                                                        {
                                                                                            uint8_t t483 = (uint8_t)(((((uint8_t *)t482) + 16))[16] != 0);
                                                                                            if (t483) {
                                                                                                goto gm_lb57;
                                                                                            }
                                                                                            gm_l100 = ((uint8_t)1);
                                                                                            goto gm_lb56;
                                                                                        }
gm_lb57:;
                                                                                        {
                                                                                            gm_l100 = ((uint8_t)0);
                                                                                            goto gm_lb56;
                                                                                        }
gm_lb58:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 427, 40);
                                                                                    }
gm_lb56:;
                                                                                    uint8_t t484 = gm_l100;
                                                                                    if (!t484) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t485 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                    uint64_t t486 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                    uint64_t t487 = gm_l67;
                                                                                    if ((uintptr_t)t487 >= (uintptr_t)(t486)) gm_trap_index((uintptr_t)t487, t486, gm_srceoep1gquqdsq, 427, 61);
                                                                                    uint8_t t488 = GM_LD(uint8_t, ((((uint8_t *)t485) + (uintptr_t)t487 * 40) + 34));
                                                                                    if (!t488) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 35));
                                                                                    uint8_t t490 = (uint8_t)!t489;
                                                                                    if (!t490) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t491 = gm_l68;
                                                                                    gm_b16_8 t492 = gm_l0;
                                                                                    uint64_t t493 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                    uint64_t t494 = gm_f_column_r91o38o(t492, t493);
                                                                                    void * t495 = (void *)((uint8_t *)&F.l12);
                                                                                    uint64_t t496 = gm_f_out_column_hr4hgng(t495);
                                                                                    gm_t2lqu8jsj511d t497;
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t497 + 0), t494);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t497 + 8), t496);
                                                                                    gm_tc70a9dbbmgkg t498;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t498 + 17, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t498 + 18, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t498 + 20, 0);
                                                                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t498), t497);
                                                                                    ((uint8_t *)&t498)[16] = 1;
                                                                                    GM_ST(gm_tc70a9dbbmgkg, (((uint8_t *)t491) + 16), t498);
                                                                                    goto gm_lb54;
                                                                                }
gm_lb55:;
                                                                            }
gm_lb54:;
                                                                        }
                                                                        goto gm_lb52;
                                                                    }
gm_lb53:;
                                                                }
gm_lb52:;
                                                                gm_b16_8 t499 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                uint8_t t500 = gm_f_is_line_string_4eahh26(t499);
                                                                if (t500) {
                                                                    void * t501 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b16_8 t502 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b0_1 t503 = gm_f_write_line_string_52gkeoc((void *)NULL, cx, NULL, t501, t502);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                    gm_l14 = ((uint64_t)1ULL);
                                                                } else {
                                                                    void * t504 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b16_8 t505 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b0_1 t506 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t504, t505);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
                                                            }
                                                            {
                                                                uint8_t t507 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 34));
                                                                if (t507) {
                                                                    gm_b16_8 t508 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b16_8 t509;
                                                                    GM_ST(void *, (uint8_t *)&t509, (void *)(gm_sh40na9qbga3l));
                                                                    GM_ST(uintptr_t, (uint8_t *)&t509 + 8, (uintptr_t)(1));
                                                                    uint8_t t510 = (gm_eq0iqiubfm7e(((uint8_t *)&t508), ((uint8_t *)&t509)));
                                                                    gm_l69 = t510;
                                                                    gm_l70 = ((uint8_t)0);
                                                                    uint8_t t511 = gm_l69;
                                                                    if (t511) {
                                                                        {
                                                                            {
                                                                                uint8_t t512 = (uint8_t)((((uint8_t *)&gm_l22))[8] != 0);
                                                                                if (!t512) {
                                                                                    goto gm_lb60;
                                                                                }
                                                                                uint64_t t513 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                                                                gm_l71 = t513;
                                                                                void * t514 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                uint64_t t515 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                uint64_t t516 = gm_l71;
                                                                                if ((uintptr_t)t516 >= (uintptr_t)(t515)) gm_trap_index((uintptr_t)t516, t515, gm_srceoep1gquqdsq, 443, 53);
                                                                                gm_b16_8 t517 = GM_LD(gm_b16_8, ((((uint8_t *)t514) + (uintptr_t)t516 * 40) + 16));
                                                                                gm_b16_8 t518;
                                                                                GM_ST(void *, (uint8_t *)&t518, (void *)(gm_sl9nvct67or45));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t518 + 8, (uintptr_t)(2));
                                                                                gm_b16_8 t519;
                                                                                GM_ST(void *, (uint8_t *)&t519, (void *)(gm_slpo22sjs83b1));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t519 + 8, (uintptr_t)(4));
                                                                                gm_b16_8 t520;
                                                                                GM_ST(void *, (uint8_t *)&t520, (void *)(gm_s9es2tos1bhfp));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t520 + 8, (uintptr_t)(4));
                                                                                gm_tfeab279c16rr t521;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 0), t518);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 16), t519);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 32), t520);
                                                                                uint8_t t522 = 0;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 0, ((uint8_t *)&t517))) t522 = 1;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 16, ((uint8_t *)&t517))) t522 = 1;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 32, ((uint8_t *)&t517))) t522 = 1;
                                                                                uint8_t t523 = (uint8_t)(t522);
                                                                                gm_l70 = t523;
                                                                                goto gm_lb59;
                                                                            }
gm_lb60:;
                                                                        }
gm_lb59:;
                                                                    }
                                                                    {
                                                                        void * t524 = (void *)((uint8_t *)&F.l16);
                                                                        uint64_t t525 = gm_l17;
                                                                        uint8_t t526 = gm_l69;
                                                                        if (t526) {
                                                                            uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 36));
                                                                            uint8_t t528 = (uint8_t)!t527;
                                                                            gm_l101 = t528;
                                                                        } else {
                                                                            gm_l101 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t529 = gm_l101;
                                                                        uint8_t t530 = gm_l69;
                                                                        uint8_t t531 = (uint8_t)!t530;
                                                                        gm_tc70a9dbbmgkg t532;
                                                                        memset(&t532, 0, sizeof t532);
                                                                        uint8_t t533 = gm_l70;
                                                                        gm_tsnno3vacsa4v t534;
                                                                        GM_ST(uint16_t, (uint8_t *)&t534 + 10, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t534 + 12, 0);
                                                                        GM_ST(uint8_t, (uint8_t *)&t534 + 41, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t534 + 42, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t534 + 44, 0);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t534 + 0), t525);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 8), t529);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 9), t531);
                                                                        GM_ST(gm_tc70a9dbbmgkg, ((uint8_t *)&t534 + 16), t532);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 40), t533);
                                                                        gm_b0_1 t535 = gm_f_push_8h1r7s6_3((void *)NULL, cx, NULL, t524, &t534);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld62_4;
                                                                        }
                                                                    }
                                                                }
                                                                uint8_t t536 = gm_f_continues_line_2cliit4(&(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l56)));
                                                                gm_l19 = t536;
                                                                gm_b16_8 t537 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                gm_b16_8 t538;
                                                                GM_ST(void *, (uint8_t *)&t538, (void *)(gm_sc8o4oaph9gbr));
                                                                GM_ST(uintptr_t, (uint8_t *)&t538 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t539;
                                                                GM_ST(void *, (uint8_t *)&t539, (void *)(gm_spod3tmkh25up));
                                                                GM_ST(uintptr_t, (uint8_t *)&t539 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t540;
                                                                GM_ST(void *, (uint8_t *)&t540, (void *)(gm_sh40na9qbga3l));
                                                                GM_ST(uintptr_t, (uint8_t *)&t540 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t541;
                                                                GM_ST(void *, (uint8_t *)&t541, (void *)(gm_s2cuflhqkkuaq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t541 + 8, (uintptr_t)(1));
                                                                gm_t0uuhaljsf410 t542;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 0), t538);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 16), t539);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 32), t540);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 48), t541);
                                                                uint8_t t543 = 0;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 0, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 16, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 32, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 48, ((uint8_t *)&t537))) t543 = 1;
                                                                uint8_t t544 = (uint8_t)(t543);
                                                                gm_l20 = t544;
                                                                uint8_t t545 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 35));
                                                                uint8_t t546 = (uint8_t)!t545;
                                                                if (t546) {
                                                                    gm_l23 = ((uint8_t)0);
                                                                }
                                                                gm_b16_8 t547 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                gm_b16_8 t548;
                                                                GM_ST(void *, (uint8_t *)&t548, (void *)(gm_sh40na9qbga3l));
                                                                GM_ST(uintptr_t, (uint8_t *)&t548 + 8, (uintptr_t)(1));
                                                                uint8_t t549 = (gm_eq0iqiubfm7e(((uint8_t *)&t547), ((uint8_t *)&t548)));
                                                                if (t549) {
                                                                    uint8_t t550 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 33));
                                                                    uint8_t t551 = (uint8_t)!t550;
                                                                    gm_l102 = t551;
                                                                } else {
                                                                    gm_l102 = ((uint8_t)0);
                                                                }
                                                            }
                                                            {
                                                                uint8_t t552 = gm_l102;
                                                                gm_l50 = t552;
                                                                uint64_t t553 = gm_l55;
                                                                gm_t8c5h7u09n10a t554;
                                                                GM_ST(uint8_t, (uint8_t *)&t554 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t554 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t554 + 4, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t554 + 0), ((uint8_t)1ULL));
                                                                GM_ST(uint64_t, ((uint8_t *)&t554 + 8), t553);
                                                                gm_l15 = t554;
                                                                goto gm_lb34;
                                                            }
                                                        }
gm_lb45:;
                                                    }
                                                    {
                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 369, 9);
                                                    }
                                                }
gm_lb34:;
                                            }
                                            {
                                                uint8_t t555 = gm_l50;
                                                if (t555) {
                                                    gm_l103 = ((uint8_t)1);
                                                } else {
                                                    uint8_t t556 = gm_l31;
                                                    if (t556) {
                                                        uint8_t t557 = gm_l21;
                                                        gm_l104 = t557;
                                                    } else {
                                                        gm_l104 = ((uint8_t)0);
                                                    }
                                                    uint8_t t558 = gm_l104;
                                                    gm_l103 = t558;
                                                }
                                                uint8_t t559 = gm_l103;
                                                gm_l21 = t559;
                                                goto gm_lb10;
                                            }
                                        }
gm_lb11:;
                                    }
                                    {
                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 292, 5);
                                    }
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
                        {
                            uint64_t t560 = gm_l25;
                            uint64_t t561 = (uint64_t)((uint64_t)t560 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t561;
                        }
                    }
                }
gm_lb7:;
            }
            {
                uint8_t t562 = gm_l13;
                if (t562) {
                    void * t563 = (void *)((uint8_t *)&F.l12);
                    gm_b0_1 t564 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t563, ((uint8_t)10ULL));
                    if (gm_unw.kind) {
                        goto gm_ld62_4;
                    }
                }
                memmove(((uint8_t *)&gm_l72), ((uint8_t *)&F.l12), 40);
            }
        }
        {
            void * t566 = (void *)((uint8_t *)&F.l16);
            gm_f_deinit_ectdopm_2(t566);
        }
        {
            void * t568 = (void *)((uint8_t *)&F.l11);
            gm_f_deinit_p1kmdo2(t568);
        }
        {
            void * t570 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_aii0n0l(t570);
        }
        {
            void * t572 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_26uqnl1(t572);
        }
        goto gm_ls573;
gm_ld62_4:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t575 = (void *)((uint8_t *)&F.l16);
            gm_f_deinit_ectdopm_2(t575);
            gm_unw = gm_saved;
        }
gm_ld62_3:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t577 = (void *)((uint8_t *)&F.l11);
            gm_f_deinit_p1kmdo2(t577);
            gm_unw = gm_saved;
        }
gm_ld62_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t579 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_aii0n0l(t579);
            gm_unw = gm_saved;
        }
gm_ld62_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t581 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_26uqnl1(t581);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls573:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l72), 40);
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
__attribute__((aligned(4))) void gm_f_layout_ufvu3cq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_layout_ufvu3cq F;
    gm_b16_8 gm_l0; /* src */
    gm_b16_8 gm_l1; /* toks */
    uint8_t gm_l3; /* bom */
    uint64_t gm_l4; /* base */
    uint64_t gm_l6; /* prev_end */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    uint8_t gm_l13; /* line_open */
    uint64_t gm_l14; /* nl */
    gm_t8c5h7u09n10a gm_l15; /* prev */
    uint64_t gm_l17; /* cur_base */
    uint64_t gm_l18; /* min_len */
    uint8_t gm_l19; /* cont_next */
    uint8_t gm_l20; /* item_ended */
    uint8_t gm_l21; /* after_lbrace */
    gm_tf5srh4mp4b3i gm_l22; /* line_head */
    uint8_t gm_l23; /* after_chain */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* idx */
    uint8_t gm_l28; /* close_tok */
    uint8_t gm_l29; /* close_brace */
    uint64_t gm_l30; /* k */
    uint8_t gm_l31; /* trailing */
    uint8_t gm_l32; /* first */
    gm_tf5srh4mp4b3i gm_l33; /* head */
    uint64_t gm_l34; /* indent */
    uint64_t gm_l36; /* v */
    uint8_t gm_l38; /* plain_ctx */
    uint8_t gm_l39; /* starts_cont */
    uint8_t gm_l40; /* is_else */
    uint64_t gm_l41; /* h */
    uint8_t gm_l42; /* chain_else */
    uint8_t gm_l43; /* continues */
    gm_tf5srh4mp4b3i gm_l44; /* aligned */
    gm_t2lqu8jsj511d gm_l46; /* v */
    uint64_t gm_l47; /* h */
    uint64_t gm_l48; /* level */
    uint8_t gm_l50; /* lbrace */
    gm_t6j6smj7qoctu gm_l51; /* l */
    gm_b16_8 gm_l52; /* text */
    uint8_t gm_l53; /* prev_ta */
    uint64_t gm_l54; /* p */
    uint64_t gm_l55; /* k */
    uint64_t gm_l57; /* pad */
    uint8_t gm_l58; /* space */
    uint64_t gm_l59; /* p */
    uint8_t gm_l61; /* tight */
    gm_b16_8 gm_l62; /* gap */
    uint64_t gm_l63; /* min_gap */
    uint64_t gm_l64; /* want */
    uint64_t gm_l65; /* have */
    uint8_t gm_l66; /* glued */
    uint64_t gm_l67; /* p */
    void * gm_l68; /* f */
    uint8_t gm_l69; /* brace */
    uint8_t gm_l70; /* chain */
    uint64_t gm_l71; /* h */
    GM_STACK_CHECK(&F, 4122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l72;
    uint8_t gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    uint8_t gm_l77;
    uint64_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    uint8_t gm_l81;
    uint8_t gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint8_t gm_l85;
    uint8_t gm_l86;
    uint8_t gm_l87;
    uint8_t gm_l88;
    uint8_t gm_l89;
    uint64_t gm_l90;
    gm_ttlblounidicj gm_l91;
    uint8_t gm_l92;
    uint8_t gm_l93;
    uint64_t gm_l94;
    uint8_t gm_l95;
    uint8_t gm_l96;
    uint8_t gm_l97;
    uint8_t gm_l98;
    uint8_t gm_l99;
    uint8_t gm_l100;
    uint8_t gm_l101;
    uint8_t gm_l102;
    uint8_t gm_l103;
    uint8_t gm_l104;
    {
        {
            {
                gm_b16_8 t63 = gm_l0;
                gm_b16_8 t64 = gm_l1;
                gm_trqfvmjtt4sij t65;
                gm_f_classify_e96658j_s8bq5vr((void *)&t65, (void *)NULL, cx, NULL, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t65;
                gm_b16_8 t66 = gm_l0;
                gm_b16_8 t67;
                GM_ST(void *, (uint8_t *)&t67, (void *)(gm_srh29phg8b30r));
                GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(3));
                uint8_t t68 = gm_f_starts_with_6vvt01e(t66, t67);
                gm_l3 = t68;
                uint8_t t69 = gm_l3;
                if (t69) {
                    gm_l4 = ((uint64_t)3ULL);
                } else {
                    gm_l4 = ((uint64_t)0ULL);
                }
                gm_trqfvmjtt4sij t70;
                gm_f_list_f0gjjbh_4_s8bq5vr((void *)&t70, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_1;
                }
                F.l5 = t70;
                uint64_t t71 = gm_l4;
                gm_l6 = t71;
                gm_l8 = ((uint64_t)0ULL);
                uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                gm_l7 = t72;
                {
                    for (;;) {
                        uint64_t t73 = gm_l8;
                        uint64_t t74 = gm_l7;
                        uint8_t t75 = (t73 < t74);
                        if (!t75) {
                            goto gm_lb2;
                        }
                        {
                            {
                                {
                                    uint64_t t76 = gm_l8;
                                    gm_l9 = t76;
                                    {
                                        void * t77 = GM_LD(void *, ((uint8_t *)&F.l2));
                                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                        uint64_t t79 = gm_l9;
                                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srceoep1gquqdsq, 258, 17);
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t77) + (uintptr_t)t79 * 40), 40);
                                    }
                                    void * t80 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t82 = gm_l6;
                                    uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&F.l10));
                                    uint64_t t84 = (uintptr_t)t82;
                                    uint64_t t85 = (uintptr_t)t83;
                                    if (t84 > t85 || t85 > (uintptr_t)t81) gm_trap_slice(t84, t85, t81, gm_srceoep1gquqdsq, 259, 18);
                                    uint64_t t86 = ((uintptr_t)t83) - (uintptr_t)t82;
                                    gm_b16_8 t87;
                                    GM_ST(void *, (uint8_t *)&t87, (void *)(((uint8_t *)t80 + (uintptr_t)t82 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(t86));
                                    void * t88 = (void *)((uint8_t *)&F.l5);
                                    gm_b0_1 t89 = gm_f_scan_gap_tkq0f9l_s8bq5vr((void *)NULL, cx, NULL, t87, t88);
                                    if (gm_unw.kind) {
                                        goto gm_ld62_2;
                                    }
                                    {
                                        void * t90 = (void *)((uint8_t *)&F.l5);
                                        uint64_t t91 = gm_l9;
                                        gm_tj63kbqqj2092 t92;
                                        GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 24, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 32, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)0ULL));
                                        GM_ST(uint64_t, ((uint8_t *)&t92 + 8), t91);
                                        gm_b0_1 t93 = gm_f_push_1e500nc_4_s8bq5vr((void *)NULL, cx, NULL, t90, &t92);
                                        if (gm_unw.kind) {
                                            goto gm_ld62_2;
                                        }
                                    }
                                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                    gm_l6 = t94;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 257, 5);
                            }
gm_lb5:;
                        }
gm_lb4:;
                        uint64_t t95 = gm_l8;
                        uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                        gm_l8 = t96;
                    }
                }
gm_lb2:;
                void * t97 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t99 = gm_l6;
                uint64_t t100 = (uintptr_t)t99;
                uint64_t t101 = (uintptr_t)t98;
                if (t100 > t101 || t101 > (uintptr_t)t98) gm_trap_slice(t100, t101, t98, gm_srceoep1gquqdsq, 263, 14);
                uint64_t t102 = ((uintptr_t)t98) - (uintptr_t)t99;
                gm_b16_8 t103;
                GM_ST(void *, (uint8_t *)&t103, (void *)(((uint8_t *)t97 + (uintptr_t)t99 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(t102));
                void * t104 = (void *)((uint8_t *)&F.l5);
                gm_b0_1 t105 = gm_f_scan_gap_tkq0f9l_s8bq5vr((void *)NULL, cx, NULL, t103, t104);
                if (gm_unw.kind) {
                    goto gm_ld62_2;
                }
            }
            {
                gm_t4c7ipjj9s3fp t106;
                gm_f_hash_map_ss6fp5u_s8bq5vr((void *)&t106, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ld62_2;
                }
                F.l11 = t106;
                gm_trqfvmjtt4sij t107;
                gm_f_list_uvfu1k1_s8bq5vr((void *)&t107, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_3;
                }
                F.l12 = t107;
                uint8_t t108 = gm_l3;
                if (t108) {
                    void * t109 = (void *)((uint8_t *)&F.l12);
                    gm_b16_8 t110;
                    GM_ST(void *, (uint8_t *)&t110, (void *)(gm_srh29phg8b30r));
                    GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(3));
                    gm_b0_1 t111 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t109, t110);
                    if (gm_unw.kind) {
                        goto gm_ld62_3;
                    }
                }
                gm_l13 = ((uint8_t)0);
                gm_l14 = ((uint64_t)0ULL);
                gm_t8c5h7u09n10a t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
                gm_l15 = t112;
                gm_trqfvmjtt4sij t113;
                gm_f_list_g3vmkan_3_s8bq5vr((void *)&t113, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_3;
                }
                F.l16 = t113;
                gm_l17 = ((uint64_t)0ULL);
                gm_l18 = ((uint64_t)0ULL);
                gm_l19 = ((uint8_t)0);
                gm_l20 = ((uint8_t)0);
                gm_l21 = ((uint8_t)0);
                gm_tf5srh4mp4b3i t114;
                memset(&t114, 0, sizeof t114);
                gm_l22 = t114;
                gm_l23 = ((uint8_t)0);
                gm_l25 = ((uint64_t)0ULL);
                uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                gm_l24 = t115;
                {
                    for (;;) {
                        {
                            uint64_t t116 = gm_l25;
                            uint64_t t117 = gm_l24;
                            uint8_t t118 = (t116 < t117);
                            if (!t118) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        {
                                            {
                                                uint64_t t119 = gm_l25;
                                                gm_l26 = t119;
                                                void * t120 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                uint64_t t122 = gm_l26;
                                                if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srceoep1gquqdsq, 293, 17);
                                                memmove(((uint8_t *)&F.l27), (((uint8_t *)t120) + (uintptr_t)t122 * 40), 40);
                                                gm_tj63kbqqj2092 t123 = GM_LD(gm_tj63kbqqj2092, ((uint8_t *)&F.l27));
                                                uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&t123) + 0));
                                                uint8_t t125 = (uint8_t)((t124 == ((uint8_t)2ULL)));
                                                gm_tj63kbqqj2092 t126;
                                                memset(&t126, 0, sizeof t126);
                                                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)2ULL));
                                                if (t125) {
                                                    uint64_t t127 = gm_l14;
                                                    uint64_t r128; bool o129 = __builtin_add_overflow(t127, ((uint64_t)1ULL), &r128);
                                                    if (o129) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 295, 13);
                                                    uint64_t t130 = r128;
                                                    gm_l14 = t130;
                                                    goto gm_lb9;
                                                }
                                                gm_l28 = ((uint8_t)0);
                                                gm_l29 = ((uint8_t)0);
                                                {
                                                    {
                                                        uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                        uint8_t t132 = (uint8_t)(t131 == ((uint8_t)0ULL));
                                                        if (!t132) {
                                                            goto gm_lb13;
                                                        }
                                                        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                        gm_l30 = t133;
                                                        void * t134 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                        uint64_t t136 = gm_l30;
                                                        if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srceoep1gquqdsq, 301, 25);
                                                        uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t134) + (uintptr_t)t136 * 40) + 35));
                                                        gm_l28 = t137;
                                                        uint8_t t138 = gm_l28;
                                                        if (t138) {
                                                            void * t139 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                            uint64_t t141 = gm_l30;
                                                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srceoep1gquqdsq, 302, 41);
                                                            gm_b16_8 t142 = GM_LD(gm_b16_8, ((((uint8_t *)t139) + (uintptr_t)t141 * 40) + 16));
                                                            gm_b16_8 t143;
                                                            GM_ST(void *, (uint8_t *)&t143, (void *)(gm_s2cuflhqkkuaq));
                                                            GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(1));
                                                            uint8_t t144 = (gm_eq0iqiubfm7e(((uint8_t *)&t142), ((uint8_t *)&t143)));
                                                            gm_l73 = t144;
                                                        } else {
                                                            gm_l73 = ((uint8_t)0);
                                                        }
                                                        uint8_t t145 = gm_l73;
                                                        gm_l29 = t145;
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                }
gm_lb12:;
                                                uint8_t t146 = gm_l13;
                                                if (t146) {
                                                    uint64_t t147 = gm_l14;
                                                    uint8_t t148 = ((t147 == ((uint64_t)0ULL)));
                                                    gm_l75 = t148;
                                                } else {
                                                    gm_l75 = ((uint8_t)0);
                                                }
                                                uint8_t t149 = gm_l75;
                                                if (t149) {
                                                    {
                                                        {
                                                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)3ULL));
                                                            if (!t151) {
                                                                goto gm_lb15;
                                                            }
                                                            gm_l76 = ((uint8_t)1);
                                                            goto gm_lb14;
                                                        }
gm_lb15:;
                                                        {
                                                            gm_l76 = ((uint8_t)0);
                                                            goto gm_lb14;
                                                        }
gm_lb16:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 304, 47);
                                                    }
gm_lb14:;
                                                    uint8_t t152 = gm_l76;
                                                    gm_l74 = t152;
                                                } else {
                                                    gm_l74 = ((uint8_t)0);
                                                }
                                            }
                                            {
                                                uint8_t t153 = gm_l74;
                                                gm_l31 = t153;
                                                {
                                                    {
                                                        uint64_t t154 = gm_l14;
                                                        uint8_t t155 = (t154 > ((uint64_t)0ULL));
                                                        if (!t155) {
                                                            goto gm_lb18;
                                                        }
                                                        uint8_t t156 = gm_l13;
                                                        if (!t156) {
                                                            goto gm_lb18;
                                                        }
                                                        void * t157 = (void *)((uint8_t *)&F.l12);
                                                        gm_b0_1 t158 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t157, ((uint8_t)10ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_ld62_4;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t159 = gm_l14;
                                                                uint8_t t160 = (t159 >= ((uint64_t)2ULL));
                                                                if (!t160) {
                                                                    goto gm_lb20;
                                                                }
                                                                uint8_t t161 = gm_l21;
                                                                uint8_t t162 = (uint8_t)!t161;
                                                                if (!t162) {
                                                                    goto gm_lb20;
                                                                }
                                                                uint8_t t163 = gm_l29;
                                                                uint8_t t164 = (uint8_t)!t163;
                                                                if (!t164) {
                                                                    goto gm_lb20;
                                                                }
                                                                void * t165 = (void *)((uint8_t *)&F.l12);
                                                                gm_b0_1 t166 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t165, ((uint8_t)10ULL));
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld62_4;
                                                                }
                                                                goto gm_lb19;
                                                            }
gm_lb20:;
                                                        }
gm_lb19:;
                                                        gm_l13 = ((uint8_t)0);
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                gm_l14 = ((uint64_t)0ULL);
                                                uint8_t t167 = gm_l13;
                                                uint8_t t168 = (uint8_t)!t167;
                                                gm_l32 = t168;
                                                uint8_t t169 = gm_l32;
                                                if (t169) {
                                                    gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                                                    uint64_t t172 = gm_l26;
                                                    gm_tf5srh4mp4b3i t173 = gm_f_next_tok_qap88op(t171, t172);
                                                    gm_l33 = t173;
                                                    gm_tf5srh4mp4b3i t174 = gm_l33;
                                                    gm_l22 = t174;
                                                    gm_l34 = ((uint64_t)0ULL);
                                                    uint8_t t175 = gm_l28;
                                                    if (t175) {
                                                        void * t176 = (void *)((uint8_t *)&F.l16);
                                                        gm_f_pop_f3uajlg_3((void *)&F.l35, t176);
                                                        gm_l23 = ((uint8_t)0);
                                                        gm_l36 = ((uint64_t)0ULL);
                                                        {
                                                            {
                                                                uint8_t t177 = (uint8_t)((((uint8_t *)&F.l35))[48] != 0);
                                                                if (!t177) {
                                                                    goto gm_lb22;
                                                                }
                                                                memmove(((uint8_t *)&F.l37), ((uint8_t *)&F.l35), 48);
                                                                uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&F.l37) + 40));
                                                                if (t178) {
                                                                    uint8_t t179 = gm_l29;
                                                                    gm_l77 = t179;
                                                                } else {
                                                                    gm_l77 = ((uint8_t)0);
                                                                }
                                                                uint8_t t180 = gm_l77;
                                                                gm_l23 = t180;
                                                                uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&F.l37));
                                                                gm_l36 = t181;
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                        }
gm_lb21:;
                                                        uint64_t t182 = gm_l36;
                                                        gm_l17 = t182;
                                                        uint64_t t183 = gm_l36;
                                                        uint64_t r184; bool o185 = __builtin_mul_overflow(t183, ((uint64_t)4ULL), &r184);
                                                        if (o185) gm_trap("integer overflow in `*`", gm_srceoep1gquqdsq, 325, 26);
                                                        uint64_t t186 = r184;
                                                        gm_l34 = t186;
                                                    } else {
                                                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t188 = (t187 > ((uint64_t)0ULL));
                                                        if (t188) {
                                                            void * t189 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x194 = t191;
                                                            uint64_t r192 = (uint64_t)(x194 - ((uint64_t)1ULL)); bool o193 = r192 > x194;
                                                            if (o193) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 327, 54);
                                                            uint64_t t195 = r192;
                                                            if ((uintptr_t)t195 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t195, t190, gm_srceoep1gquqdsq, 327, 48);
                                                            uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)t189) + (uintptr_t)t195 * 48));
                                                            uint64_t r197; bool o198 = __builtin_add_overflow(t196, ((uint64_t)1ULL), &r197);
                                                            if (o198) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 327, 48);
                                                            uint64_t t199 = r197;
                                                            gm_l78 = t199;
                                                        } else {
                                                            gm_l78 = ((uint64_t)0ULL);
                                                        }
                                                        uint64_t t200 = gm_l78;
                                                        gm_l17 = t200;
                                                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t202 = ((t201 == ((uint64_t)0ULL)));
                                                        if (t202) {
                                                            gm_l79 = ((uint8_t)1);
                                                        } else {
                                                            void * t203 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x208 = t205;
                                                            uint64_t r206 = (uint64_t)(x208 - ((uint64_t)1ULL)); bool o207 = r206 > x208;
                                                            if (o207) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 328, 54);
                                                            uint64_t t209 = r206;
                                                            if ((uintptr_t)t209 >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)t209, t204, gm_srceoep1gquqdsq, 328, 48);
                                                            uint8_t t210 = GM_LD(uint8_t, ((((uint8_t *)t203) + (uintptr_t)t209 * 48) + 8));
                                                            gm_l79 = t210;
                                                        }
                                                        uint8_t t211 = gm_l79;
                                                        gm_l38 = t211;
                                                        gm_l39 = ((uint8_t)0);
                                                        gm_l40 = ((uint8_t)0);
                                                        {
                                                            {
                                                                uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                                                                if (!t212) {
                                                                    goto gm_lb24;
                                                                }
                                                                uint64_t t213 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                                gm_l41 = t213;
                                                                void * t214 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t216 = gm_l41;
                                                                if ((uintptr_t)t216 >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)t216, t215, gm_srceoep1gquqdsq, 332, 35);
                                                                gm_b16_8 t217 = GM_LD(gm_b16_8, ((((uint8_t *)t214) + (uintptr_t)t216 * 40) + 16));
                                                                gm_b16_8 t218;
                                                                GM_ST(void *, (uint8_t *)&t218, (void *)(gm_s920dpvvv6cej));
                                                                GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(3));
                                                                gm_b16_8 t219;
                                                                GM_ST(void *, (uint8_t *)&t219, (void *)(gm_spi47lg4tr80j));
                                                                GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(2));
                                                                gm_b16_8 t220;
                                                                GM_ST(void *, (uint8_t *)&t220, (void *)(gm_s9es2tos1bhfp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(4));
                                                                gm_tfeab279c16rr t221;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 0), t218);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 16), t219);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 32), t220);
                                                                uint8_t t222 = 0;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 0, ((uint8_t *)&t217))) t222 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 16, ((uint8_t *)&t217))) t222 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 32, ((uint8_t *)&t217))) t222 = 1;
                                                                uint8_t t223 = (uint8_t)(t222);
                                                                if (t223) {
                                                                    gm_l80 = ((uint8_t)1);
                                                                } else {
                                                                    gm_b16_8 t224 = gm_l0;
                                                                    void * t225 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                    uint64_t t227 = gm_l41;
                                                                    if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srceoep1gquqdsq, 333, 52);
                                                                    uint8_t t228 = gm_f_continues_with_name_ejtvq2k(t224, &(*(gm_t88jm1dgsmkjs *)(((uint8_t *)t225) + (uintptr_t)t227 * 40)));
                                                                    if (t228) {
                                                                        gm_l82 = ((uint8_t)1);
                                                                    } else {
                                                                        void * t229 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                        uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                        uint64_t t231 = gm_l41;
                                                                        if ((uintptr_t)t231 >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)t231, t230, gm_srceoep1gquqdsq, 333, 86);
                                                                        uint8_t t232 = gm_f_starts_with_operator_e41epnv(&(*(gm_t88jm1dgsmkjs *)(((uint8_t *)t229) + (uintptr_t)t231 * 40)));
                                                                        gm_l82 = t232;
                                                                    }
                                                                    uint8_t t233 = gm_l82;
                                                                    if (t233) {
                                                                        uint8_t t234 = gm_l20;
                                                                        uint8_t t235 = (uint8_t)!t234;
                                                                        gm_l81 = t235;
                                                                    } else {
                                                                        gm_l81 = ((uint8_t)0);
                                                                    }
                                                                    uint8_t t236 = gm_l81;
                                                                    gm_l80 = t236;
                                                                }
                                                                uint8_t t237 = gm_l80;
                                                                gm_l39 = t237;
                                                                void * t238 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t240 = gm_l41;
                                                                if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_srceoep1gquqdsq, 334, 31);
                                                                gm_b16_8 t241 = GM_LD(gm_b16_8, ((((uint8_t *)t238) + (uintptr_t)t240 * 40) + 16));
                                                                gm_b16_8 t242;
                                                                GM_ST(void *, (uint8_t *)&t242, (void *)(gm_s9es2tos1bhfp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(4));
                                                                uint8_t t243 = (gm_eq0iqiubfm7e(((uint8_t *)&t241), ((uint8_t *)&t242)));
                                                                gm_l40 = t243;
                                                                goto gm_lb23;
                                                            }
gm_lb24:;
                                                        }
gm_lb23:;
                                                        uint8_t t244 = gm_l23;
                                                        if (t244) {
                                                            {
                                                                {
                                                                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)0ULL));
                                                                    if (!t246) {
                                                                        goto gm_lb26;
                                                                    }
                                                                    gm_l85 = ((uint8_t)1);
                                                                    goto gm_lb25;
                                                                }
gm_lb26:;
                                                                {
                                                                    gm_l85 = ((uint8_t)0);
                                                                    goto gm_lb25;
                                                                }
gm_lb27:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 336, 47);
                                                            }
gm_lb25:;
                                                            uint8_t t247 = gm_l85;
                                                            gm_l84 = t247;
                                                        } else {
                                                            gm_l84 = ((uint8_t)0);
                                                        }
                                                        uint8_t t248 = gm_l84;
                                                        if (t248) {
                                                            uint8_t t249 = gm_l40;
                                                            gm_l83 = t249;
                                                        } else {
                                                            gm_l83 = ((uint8_t)0);
                                                        }
                                                        uint8_t t250 = gm_l83;
                                                        gm_l42 = t250;
                                                        uint8_t t251 = gm_l38;
                                                        if (t251) {
                                                            uint8_t t252 = gm_l42;
                                                            uint8_t t253 = (uint8_t)!t252;
                                                            gm_l88 = t253;
                                                        } else {
                                                            gm_l88 = ((uint8_t)0);
                                                        }
                                                        uint8_t t254 = gm_l88;
                                                        if (t254) {
                                                            uint8_t t255 = gm_l21;
                                                            uint8_t t256 = (uint8_t)!t255;
                                                            gm_l87 = t256;
                                                        } else {
                                                            gm_l87 = ((uint8_t)0);
                                                        }
                                                        uint8_t t257 = gm_l87;
                                                        if (t257) {
                                                            uint8_t t258 = gm_l19;
                                                            if (t258) {
                                                                gm_l89 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t259 = gm_l39;
                                                                gm_l89 = t259;
                                                            }
                                                            uint8_t t260 = gm_l89;
                                                            gm_l86 = t260;
                                                        } else {
                                                            gm_l86 = ((uint8_t)0);
                                                        }
                                                        uint8_t t261 = gm_l86;
                                                        gm_l43 = t261;
                                                        gm_tf5srh4mp4b3i t262;
                                                        memset(&t262, 0, sizeof t262);
                                                        gm_l44 = t262;
                                                        uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t264 = (t263 > ((uint64_t)0ULL));
                                                        if (t264) {
                                                            void * t265 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x270 = t267;
                                                            uint64_t r268 = (uint64_t)(x270 - ((uint64_t)1ULL)); bool o269 = r268 > x270;
                                                            if (o269) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 342, 32);
                                                            uint64_t t271 = r268;
                                                            if ((uintptr_t)t271 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t271, t266, gm_srceoep1gquqdsq, 342, 26);
                                                            memmove(((uint8_t *)&F.l45), (((uint8_t *)t265) + (uintptr_t)t271 * 48), 48);
                                                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l45) + 9));
                                                            if (t272) {
                                                                {
                                                                    {
                                                                        uint8_t t273 = (uint8_t)(((((uint8_t *)&F.l45) + 16))[16] != 0);
                                                                        if (!t273) {
                                                                            goto gm_lb29;
                                                                        }
                                                                        gm_t2lqu8jsj511d t274 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)&F.l45) + 16));
                                                                        gm_l46 = t274;
                                                                        {
                                                                            {
                                                                                uint8_t t275 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                                                                                if (!t275) {
                                                                                    goto gm_lb31;
                                                                                }
                                                                                uint64_t t276 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                                                gm_l47 = t276;
                                                                                gm_b16_8 t277 = gm_l0;
                                                                                void * t278 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                uint64_t t280 = gm_l47;
                                                                                if ((uintptr_t)t280 >= (uintptr_t)(t279)) gm_trap_index((uintptr_t)t280, t279, gm_srceoep1gquqdsq, 346, 48);
                                                                                uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)t278) + (uintptr_t)t280 * 40));
                                                                                uint64_t t282 = gm_f_column_r91o38o(t277, t281);
                                                                                uint64_t t283 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                                                                                uint8_t t284 = ((t282 == t283));
                                                                                if (t284) {
                                                                                    uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                                                    gm_tf5srh4mp4b3i t286;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t286 + 9, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t286 + 10, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t286 + 12, 0);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t286), t285);
                                                                                    ((uint8_t *)&t286)[8] = 1;
                                                                                    gm_l44 = t286;
                                                                                }
                                                                                goto gm_lb30;
                                                                            }
gm_lb31:;
                                                                        }
gm_lb30:;
                                                                        goto gm_lb28;
                                                                    }
gm_lb29:;
                                                                }
gm_lb28:;
                                                            }
                                                        }
                                                        uint64_t t287 = gm_l17;
                                                        gm_l48 = t287;
                                                        uint8_t t288 = gm_l43;
                                                        if (t288) {
                                                            uint64_t t289 = gm_l48;
                                                            uint64_t r290; bool o291 = __builtin_add_overflow(t289, ((uint64_t)1ULL), &r290);
                                                            if (o291) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 352, 32);
                                                            uint64_t t292 = r290;
                                                            gm_l48 = t292;
                                                        }
                                                        uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l44))[8] != 0);
                                                        if (t293) {
                                                            uint64_t t294 = GM_LD(uint64_t, ((uint8_t *)&gm_l44));
                                                            gm_l90 = t294;
                                                        } else {
                                                            uint64_t t295 = gm_l48;
                                                            uint64_t r296; bool o297 = __builtin_mul_overflow(t295, ((uint64_t)4ULL), &r296);
                                                            if (o297) gm_trap("integer overflow in `*`", gm_srceoep1gquqdsq, 353, 37);
                                                            uint64_t t298 = r296;
                                                            gm_l90 = t298;
                                                        }
                                                        uint64_t t299 = gm_l90;
                                                        gm_l34 = t299;
                                                    }
                                                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                    gm_l18 = t300;
                                                    void * t301 = (void *)((uint8_t *)&F.l12);
                                                    uint64_t t302 = gm_l34;
                                                    gm_b0_1 t303 = gm_f_push_spaces_732bua4_s8bq5vr((void *)NULL, cx, NULL, t301, t302);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld62_4;
                                                    }
                                                    gm_l13 = ((uint8_t)1);
                                                    gm_t8c5h7u09n10a t304;
                                                    GM_ST(uint8_t, (uint8_t *)&t304 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t304 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t304 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)0ULL));
                                                    gm_l15 = t304;
                                                } else {
                                                    uint8_t t305 = gm_l28;
                                                    if (t305) {
                                                        {
                                                            {
                                                                {
                                                                    void * t306 = (void *)((uint8_t *)&F.l16);
                                                                    gm_f_pop_f3uajlg_3((void *)&gm_l91, t306);
                                                                }
                                                                uint8_t t307 = (uint8_t)((((uint8_t *)&gm_l91))[48] != 0);
                                                                if (!t307) {
                                                                    goto gm_lb33;
                                                                }
                                                                {
                                                                    memmove(((uint8_t *)&F.l49), ((uint8_t *)&gm_l91), 48);
                                                                }
                                                                uint8_t t308 = GM_LD(uint8_t, (((uint8_t *)&F.l49) + 40));
                                                                if (t308) {
                                                                    uint8_t t309 = gm_l29;
                                                                    gm_l92 = t309;
                                                                } else {
                                                                    gm_l92 = ((uint8_t)0);
                                                                }
                                                                uint8_t t310 = gm_l92;
                                                                gm_l23 = t310;
                                                                uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                uint64_t t312 = gm_l18;
                                                                uint8_t t313 = (t311 < t312);
                                                                if (t313) {
                                                                    uint64_t t314 = GM_LD(uint64_t, ((uint8_t *)&F.l49));
                                                                    gm_l17 = t314;
                                                                    uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                    gm_l18 = t315;
                                                                }
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                        }
gm_lb32:;
                                                    }
                                                }
                                            }
                                            {
                                                gm_l50 = ((uint8_t)0);
                                                {
                                                    {
                                                        {
                                                            uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t317 = (uint8_t)(t316 == ((uint8_t)2ULL));
                                                            if (!t317) {
                                                                goto gm_lb35;
                                                            }
                                                            goto gm_lb34;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t319 = (uint8_t)(t318 == ((uint8_t)1ULL));
                                                            if (!t319) {
                                                                goto gm_lb36;
                                                            }
                                                            void * t320 = (void *)((uint8_t *)&F.l12);
                                                            gm_b0_1 t321 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t320, ((uint8_t)59ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t322;
                                                            GM_ST(uint8_t, (uint8_t *)&t322 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t322 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t322 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t322;
                                                            gm_l19 = ((uint8_t)0);
                                                            gm_l20 = ((uint8_t)1);
                                                            goto gm_lb34;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t324 = (uint8_t)(t323 == ((uint8_t)3ULL));
                                                            if (!t324) {
                                                                goto gm_lb37;
                                                            }
                                                            memmove(((uint8_t *)&gm_l51), (((uint8_t *)&F.l27) + 8), 32);
                                                            uint8_t t325 = gm_l32;
                                                            uint8_t t326 = (uint8_t)!t325;
                                                            if (t326) {
                                                                {
                                                                    {
                                                                        uint64_t t327 = GM_LD(uint64_t, ((((uint8_t *)&gm_l51) + 16) + 8));
                                                                        uint8_t t328 = (t327 > ((uint64_t)0ULL));
                                                                        if (!t328) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_b16_8 t329 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
                                                                        uint8_t t330 = gm_f_only_spaces_bvta5sq(t329);
                                                                        if (!t330) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        void * t331 = (void *)((uint8_t *)&F.l12);
                                                                        gm_b16_8 t332 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
                                                                        gm_b0_1 t333 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t331, t332);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld62_4;
                                                                        }
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                    void * t334 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b0_1 t335 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t334, ((uint8_t)32ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
gm_lb38:;
                                                            }
                                                            void * t336 = (void *)((uint8_t *)&F.l12);
                                                            gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                                            gm_b0_1 t338 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t336, t337);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t339;
                                                            GM_ST(uint8_t, (uint8_t *)&t339 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t339 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t339 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t339 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t339 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t339;
                                                            goto gm_lb34;
                                                        }
gm_lb37:;
                                                        {
                                                            uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t341 = (uint8_t)(t340 == ((uint8_t)4ULL));
                                                            if (!t341) {
                                                                goto gm_lb40;
                                                            }
                                                            gm_b16_8 t342 = GM_LD(gm_b16_8, (((uint8_t *)&F.l27) + 8));
                                                            gm_l52 = t342;
                                                            gm_l53 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)1ULL));
                                                                    if (!t344) {
                                                                        goto gm_lb42;
                                                                    }
                                                                    uint64_t t345 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                    gm_l54 = t345;
                                                                    void * t346 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                    uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                    uint64_t t348 = gm_l54;
                                                                    if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srceoep1gquqdsq, 390, 47);
                                                                    uint8_t t349 = GM_LD(uint8_t, ((((uint8_t *)t346) + (uintptr_t)t348 * 40) + 33));
                                                                    gm_l53 = t349;
                                                                    goto gm_lb41;
                                                                }
gm_lb42:;
                                                            }
gm_lb41:;
                                                            {
                                                                {
                                                                    uint8_t t350 = gm_l32;
                                                                    uint8_t t351 = (uint8_t)!t350;
                                                                    if (!t351) {
                                                                        goto gm_lb44;
                                                                    }
                                                                    uint8_t t352 = gm_l53;
                                                                    uint8_t t353 = (uint8_t)!t352;
                                                                    if (!t353) {
                                                                        goto gm_lb44;
                                                                    }
                                                                    void * t354 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b0_1 t355 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t354, ((uint8_t)32ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                    goto gm_lb43;
                                                                }
gm_lb44:;
                                                            }
gm_lb43:;
                                                            void * t356 = (void *)((uint8_t *)&F.l12);
                                                            gm_b16_8 t357 = gm_l52;
                                                            gm_b16_8 t358;
                                                            GM_ST(void *, (uint8_t *)&t358, (void *)(gm_skmt2kt2p7v0u));
                                                            GM_ST(uintptr_t, (uint8_t *)&t358 + 8, (uintptr_t)(2));
                                                            gm_b16_8 t359;
                                                            GM_ST(void *, (uint8_t *)&t359, (void *)(gm_so514oj5nbhcu));
                                                            GM_ST(uintptr_t, (uint8_t *)&t359 + 8, (uintptr_t)(1));
                                                            gm_b0_1 t360 = gm_f_replace_lf6hcmn_s8bq5vr((void *)NULL, cx, NULL, t356, t357, t358, t359);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t361;
                                                            GM_ST(uint8_t, (uint8_t *)&t361 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t361 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t361 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t361 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t361 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t361;
                                                            goto gm_lb34;
                                                        }
gm_lb40:;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                                uint8_t t363 = (uint8_t)(t362 == ((uint8_t)0ULL));
                                                                if (!t363) {
                                                                    goto gm_lb45;
                                                                }
                                                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                                gm_l55 = t364;
                                                                void * t365 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t367 = gm_l55;
                                                                if ((uintptr_t)t367 >= (uintptr_t)(t366)) gm_trap_index((uintptr_t)t367, t366, gm_srceoep1gquqdsq, 397, 25);
                                                                memmove(((uint8_t *)&F.l56), (((uint8_t *)t365) + (uintptr_t)t367 * 40), 40);
                                                                gm_l57 = ((uint64_t)1ULL);
                                                                gm_l58 = ((uint8_t)0);
                                                                {
                                                                    {
                                                                        uint8_t t368 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t369 = (uint8_t)(t368 == ((uint8_t)0ULL));
                                                                        if (!t369) {
                                                                            goto gm_lb47;
                                                                        }
                                                                        goto gm_lb46;
                                                                    }
gm_lb47:;
                                                                    {
                                                                        uint8_t t370 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t371 = (uint8_t)(t370 == ((uint8_t)1ULL));
                                                                        if (!t371) {
                                                                            goto gm_lb48;
                                                                        }
                                                                        uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                        gm_l59 = t372;
                                                                        {
                                                                            void * t373 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint64_t t375 = gm_l59;
                                                                            if ((uintptr_t)t375 >= (uintptr_t)(t374)) gm_trap_index((uintptr_t)t375, t374, gm_srceoep1gquqdsq, 403, 34);
                                                                            memmove(((uint8_t *)&F.l60), (((uint8_t *)t373) + (uintptr_t)t375 * 40), 40);
                                                                        }
                                                                        uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)&F.l60) + 33));
                                                                        if (t376) {
                                                                            gm_l93 = ((uint8_t)1);
                                                                        } else {
                                                                            uint8_t t377 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 32));
                                                                            gm_l93 = t377;
                                                                        }
                                                                        uint8_t t378 = gm_l93;
                                                                        gm_l61 = t378;
                                                                        void * t379 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                        uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                        uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l60) + 8));
                                                                        uint64_t t382 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                        uint64_t t383 = (uintptr_t)t381;
                                                                        uint64_t t384 = (uintptr_t)t382;
                                                                        if (t383 > t384 || t384 > (uintptr_t)t380) gm_trap_slice(t383, t384, t380, gm_srceoep1gquqdsq, 405, 32);
                                                                        uint64_t t385 = ((uintptr_t)t382) - (uintptr_t)t381;
                                                                        gm_b16_8 t386;
                                                                        GM_ST(void *, (uint8_t *)&t386, (void *)(((uint8_t *)t379 + (uintptr_t)t381 * 1)));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t386 + 8, (uintptr_t)(t385));
                                                                        gm_l62 = t386;
                                                                        {
                                                                            gm_b16_8 t387 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                            gm_b16_8 t388;
                                                                            GM_ST(void *, (uint8_t *)&t388, (void *)(gm_ss67f0gmfen1m));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t388 + 8, (uintptr_t)(2));
                                                                            gm_b16_8 t389;
                                                                            GM_ST(void *, (uint8_t *)&t389, (void *)(gm_sm8obe455p2d9));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t389 + 8, (uintptr_t)(2));
                                                                            gm_t6j6smj7qoctu t390;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t390 + 0), t388);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t390 + 16), t389);
                                                                            uint8_t t391 = 0;
                                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t390) + 0, ((uint8_t *)&t387))) t391 = 1;
                                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t390) + 16, ((uint8_t *)&t387))) t391 = 1;
                                                                            uint8_t t392 = (uint8_t)(t391);
                                                                            if (t392) {
                                                                                gm_l63 = ((uint64_t)1ULL);
                                                                            } else {
                                                                                gm_l63 = ((uint64_t)2ULL);
                                                                            }
                                                                        }
                                                                        {
                                                                            {
                                                                                uint8_t t393 = gm_l61;
                                                                                uint8_t t394 = (uint8_t)!t393;
                                                                                if (!t394) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                uint64_t t395 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                                uint64_t t396 = gm_l63;
                                                                                uint8_t t397 = (t395 >= t396);
                                                                                if (!t397) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                gm_b16_8 t398 = gm_l62;
                                                                                uint8_t t399 = gm_f_only_spaces_bvta5sq(t398);
                                                                                if (!t399) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                {
                                                                                    gm_b16_8 t400 = gm_l0;
                                                                                    uint8_t t401 = gm_f_keeps_padding_m0v49h1(t400, &(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l60)), &(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l56)));
                                                                                    if (!t401) {
                                                                                        goto gm_lb50;
                                                                                    }
                                                                                }
                                                                                void * t402 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                gm_b16_8 t404 = gm_l0;
                                                                                uint64_t t405 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                uint64_t t406 = gm_f_line_start_pl10jt5(t404, t405);
                                                                                uint64_t t407 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                uint64_t t408 = (uintptr_t)t406;
                                                                                uint64_t t409 = (uintptr_t)t407;
                                                                                if (t408 > t409 || t409 > (uintptr_t)t403) gm_trap_slice(t408, t409, t403, gm_srceoep1gquqdsq, 413, 53);
                                                                                uint64_t t410 = ((uintptr_t)t407) - (uintptr_t)t406;
                                                                                gm_b16_8 t411;
                                                                                GM_ST(void *, (uint8_t *)&t411, (void *)(((uint8_t *)t402 + (uintptr_t)t406 * 1)));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t411 + 8, (uintptr_t)(t410));
                                                                                uint64_t t412 = gm_f_relative_column_ctuu0pd(t411);
                                                                                gm_l64 = t412;
                                                                                gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                                                gm_b16_8 t414 = GM_LD(gm_b16_8, ((uint8_t *)&t413));
                                                                                gm_b16_8 t415 = gm_f_last_line_hk6q5l4(t414);
                                                                                uint64_t t416 = gm_f_relative_column_ctuu0pd(t415);
                                                                                gm_l65 = t416;
                                                                                uint64_t t417 = gm_l64;
                                                                                uint64_t t418 = gm_l65;
                                                                                uint8_t t419 = (t417 > t418);
                                                                                if (t419) {
                                                                                    uint64_t t420 = gm_l64;
                                                                                    uint64_t t421 = gm_l65;
                                                                                    uint64_t x424 = t420;
                                                                                    uint64_t r422 = (uint64_t)(x424 - t421); bool o423 = r422 > x424;
                                                                                    if (o423) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 415, 53);
                                                                                    uint64_t t425 = r422;
                                                                                    gm_l94 = t425;
                                                                                } else {
                                                                                    gm_l94 = ((uint64_t)1ULL);
                                                                                }
                                                                                uint64_t t426 = gm_l94;
                                                                                gm_l57 = t426;
                                                                                goto gm_lb49;
                                                                            }
gm_lb50:;
                                                                        }
gm_lb49:;
                                                                        uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                        uint8_t t428 = ((t427 == ((uint64_t)0ULL)));
                                                                        if (t428) {
                                                                            void * t429 = GM_LD(void *, (((uint8_t *)&F.l60) + 16));
                                                                            uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 16) + 8));
                                                                            uint64_t t431 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 16) + 8));
                                                                            uint64_t x434 = t431;
                                                                            uint64_t r432 = (uint64_t)(x434 - ((uint64_t)1ULL)); bool o433 = r432 > x434;
                                                                            if (o433) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 418, 70);
                                                                            uint64_t t435 = r432;
                                                                            if ((uintptr_t)t435 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t435, t430, gm_srceoep1gquqdsq, 418, 59);
                                                                            uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)t429) + (uintptr_t)t435 * 1));
                                                                            uint8_t t437 = gm_f_is_word_kb7cdmu(t436);
                                                                            gm_l96 = t437;
                                                                        } else {
                                                                            gm_l96 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t438 = gm_l96;
                                                                        if (t438) {
                                                                            void * t439 = GM_LD(void *, (((uint8_t *)&F.l56) + 16));
                                                                            uint64_t t440 = GM_LD(uint64_t, ((((uint8_t *)&F.l56) + 16) + 8));
                                                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t440)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t440, gm_srceoep1gquqdsq, 418, 103);
                                                                            uint8_t t441 = GM_LD(uint8_t, (((uint8_t *)t439) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                                            uint8_t t442 = gm_f_is_word_kb7cdmu(t441);
                                                                            gm_l95 = t442;
                                                                        } else {
                                                                            gm_l95 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t443 = gm_l95;
                                                                        gm_l66 = t443;
                                                                        uint8_t t444 = gm_l66;
                                                                        uint8_t t445 = (uint8_t)!t444;
                                                                        if (t445) {
                                                                            uint8_t t446 = gm_l61;
                                                                            uint8_t t447 = (uint8_t)!t446;
                                                                            if (t447) {
                                                                                gm_l99 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t448 = GM_LD(gm_b16_8, (((uint8_t *)&F.l60) + 16));
                                                                                gm_b16_8 t449 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                                void * t450 = (void *)((uint8_t *)&F.l11);
                                                                                uint8_t t451 = gm_f_would_merge_44g1m96_s8bq5vr((void *)NULL, cx, NULL, t448, t449, t450);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ld62_4;
                                                                                }
                                                                                gm_l99 = t451;
                                                                            }
                                                                            uint8_t t452 = gm_l99;
                                                                            if (t452) {
                                                                                gm_l98 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t453 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                                                gm_b16_8 t454 = GM_LD(gm_b16_8, ((uint8_t *)&t453));
                                                                                gm_b16_8 t455 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                                uint8_t t456 = gm_f_merges_with_tail_ijmh3nm_s8bq5vr((void *)NULL, cx, NULL, t454, t455);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ld62_4;
                                                                                }
                                                                                gm_l98 = t456;
                                                                            }
                                                                            uint8_t t457 = gm_l98;
                                                                            gm_l97 = t457;
                                                                        } else {
                                                                            gm_l97 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t458 = gm_l97;
                                                                        gm_l58 = t458;
                                                                        goto gm_lb46;
                                                                    }
gm_lb48:;
                                                                    {
                                                                        uint8_t t459 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t460 = (uint8_t)(t459 == ((uint8_t)2ULL));
                                                                        if (!t460) {
                                                                            goto gm_lb51;
                                                                        }
                                                                        uint8_t t461 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 32));
                                                                        uint8_t t462 = (uint8_t)!t461;
                                                                        gm_l58 = t462;
                                                                        goto gm_lb46;
                                                                    }
gm_lb51:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 400, 17);
                                                                }
gm_lb46:;
                                                            }
                                                            {
                                                                uint8_t t463 = gm_l58;
                                                                if (t463) {
                                                                    void * t464 = (void *)((uint8_t *)&F.l12);
                                                                    uint64_t t465 = gm_l57;
                                                                    gm_b0_1 t466 = gm_f_push_spaces_732bua4_s8bq5vr((void *)NULL, cx, NULL, t464, t465);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t467 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t468 = (uint8_t)(t467 == ((uint8_t)1ULL));
                                                                        if (!t468) {
                                                                            goto gm_lb53;
                                                                        }
                                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                        gm_l67 = t469;
                                                                        uint64_t t470 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                        uint8_t t471 = (t470 > ((uint64_t)0ULL));
                                                                        if (t471) {
                                                                            void * t472 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                                            uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                            uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                            uint64_t x477 = t474;
                                                                            uint64_t r475 = (uint64_t)(x477 - ((uint64_t)1ULL)); bool o476 = r475 > x477;
                                                                            if (o476) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 426, 37);
                                                                            uint64_t t478 = r475;
                                                                            if ((uintptr_t)t478 >= (uintptr_t)(t473)) gm_trap_index((uintptr_t)t478, t473, gm_srceoep1gquqdsq, 426, 31);
                                                                            void * t479 = (void *)(((uint8_t *)t472) + (uintptr_t)t478 * 48);
                                                                            gm_l68 = t479;
                                                                            {
                                                                                {
                                                                                    void * t480 = gm_l68;
                                                                                    uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)t480) + 9));
                                                                                    if (!t481) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t482 = gm_l68;
                                                                                    {
                                                                                        {
                                                                                            uint8_t t483 = (uint8_t)(((((uint8_t *)t482) + 16))[16] != 0);
                                                                                            if (t483) {
                                                                                                goto gm_lb57;
                                                                                            }
                                                                                            gm_l100 = ((uint8_t)1);
                                                                                            goto gm_lb56;
                                                                                        }
gm_lb57:;
                                                                                        {
                                                                                            gm_l100 = ((uint8_t)0);
                                                                                            goto gm_lb56;
                                                                                        }
gm_lb58:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 427, 40);
                                                                                    }
gm_lb56:;
                                                                                    uint8_t t484 = gm_l100;
                                                                                    if (!t484) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t485 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                    uint64_t t486 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                    uint64_t t487 = gm_l67;
                                                                                    if ((uintptr_t)t487 >= (uintptr_t)(t486)) gm_trap_index((uintptr_t)t487, t486, gm_srceoep1gquqdsq, 427, 61);
                                                                                    uint8_t t488 = GM_LD(uint8_t, ((((uint8_t *)t485) + (uintptr_t)t487 * 40) + 34));
                                                                                    if (!t488) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 35));
                                                                                    uint8_t t490 = (uint8_t)!t489;
                                                                                    if (!t490) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t491 = gm_l68;
                                                                                    gm_b16_8 t492 = gm_l0;
                                                                                    uint64_t t493 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                    uint64_t t494 = gm_f_column_r91o38o(t492, t493);
                                                                                    void * t495 = (void *)((uint8_t *)&F.l12);
                                                                                    uint64_t t496 = gm_f_out_column_hr4hgng(t495);
                                                                                    gm_t2lqu8jsj511d t497;
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t497 + 0), t494);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t497 + 8), t496);
                                                                                    gm_tc70a9dbbmgkg t498;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t498 + 17, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t498 + 18, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t498 + 20, 0);
                                                                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t498), t497);
                                                                                    ((uint8_t *)&t498)[16] = 1;
                                                                                    GM_ST(gm_tc70a9dbbmgkg, (((uint8_t *)t491) + 16), t498);
                                                                                    goto gm_lb54;
                                                                                }
gm_lb55:;
                                                                            }
gm_lb54:;
                                                                        }
                                                                        goto gm_lb52;
                                                                    }
gm_lb53:;
                                                                }
gm_lb52:;
                                                                gm_b16_8 t499 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                uint8_t t500 = gm_f_is_line_string_4eahh26(t499);
                                                                if (t500) {
                                                                    void * t501 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b16_8 t502 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b0_1 t503 = gm_f_write_line_string_52gkeoc_s8bq5vr((void *)NULL, cx, NULL, t501, t502);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                    gm_l14 = ((uint64_t)1ULL);
                                                                } else {
                                                                    void * t504 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b16_8 t505 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b0_1 t506 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t504, t505);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
                                                            }
                                                            {
                                                                uint8_t t507 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 34));
                                                                if (t507) {
                                                                    gm_b16_8 t508 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b16_8 t509;
                                                                    GM_ST(void *, (uint8_t *)&t509, (void *)(gm_sh40na9qbga3l));
                                                                    GM_ST(uintptr_t, (uint8_t *)&t509 + 8, (uintptr_t)(1));
                                                                    uint8_t t510 = (gm_eq0iqiubfm7e(((uint8_t *)&t508), ((uint8_t *)&t509)));
                                                                    gm_l69 = t510;
                                                                    gm_l70 = ((uint8_t)0);
                                                                    uint8_t t511 = gm_l69;
                                                                    if (t511) {
                                                                        {
                                                                            {
                                                                                uint8_t t512 = (uint8_t)((((uint8_t *)&gm_l22))[8] != 0);
                                                                                if (!t512) {
                                                                                    goto gm_lb60;
                                                                                }
                                                                                uint64_t t513 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                                                                gm_l71 = t513;
                                                                                void * t514 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                uint64_t t515 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                uint64_t t516 = gm_l71;
                                                                                if ((uintptr_t)t516 >= (uintptr_t)(t515)) gm_trap_index((uintptr_t)t516, t515, gm_srceoep1gquqdsq, 443, 53);
                                                                                gm_b16_8 t517 = GM_LD(gm_b16_8, ((((uint8_t *)t514) + (uintptr_t)t516 * 40) + 16));
                                                                                gm_b16_8 t518;
                                                                                GM_ST(void *, (uint8_t *)&t518, (void *)(gm_sl9nvct67or45));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t518 + 8, (uintptr_t)(2));
                                                                                gm_b16_8 t519;
                                                                                GM_ST(void *, (uint8_t *)&t519, (void *)(gm_slpo22sjs83b1));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t519 + 8, (uintptr_t)(4));
                                                                                gm_b16_8 t520;
                                                                                GM_ST(void *, (uint8_t *)&t520, (void *)(gm_s9es2tos1bhfp));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t520 + 8, (uintptr_t)(4));
                                                                                gm_tfeab279c16rr t521;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 0), t518);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 16), t519);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 32), t520);
                                                                                uint8_t t522 = 0;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 0, ((uint8_t *)&t517))) t522 = 1;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 16, ((uint8_t *)&t517))) t522 = 1;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 32, ((uint8_t *)&t517))) t522 = 1;
                                                                                uint8_t t523 = (uint8_t)(t522);
                                                                                gm_l70 = t523;
                                                                                goto gm_lb59;
                                                                            }
gm_lb60:;
                                                                        }
gm_lb59:;
                                                                    }
                                                                    {
                                                                        void * t524 = (void *)((uint8_t *)&F.l16);
                                                                        uint64_t t525 = gm_l17;
                                                                        uint8_t t526 = gm_l69;
                                                                        if (t526) {
                                                                            uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 36));
                                                                            uint8_t t528 = (uint8_t)!t527;
                                                                            gm_l101 = t528;
                                                                        } else {
                                                                            gm_l101 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t529 = gm_l101;
                                                                        uint8_t t530 = gm_l69;
                                                                        uint8_t t531 = (uint8_t)!t530;
                                                                        gm_tc70a9dbbmgkg t532;
                                                                        memset(&t532, 0, sizeof t532);
                                                                        uint8_t t533 = gm_l70;
                                                                        gm_tsnno3vacsa4v t534;
                                                                        GM_ST(uint16_t, (uint8_t *)&t534 + 10, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t534 + 12, 0);
                                                                        GM_ST(uint8_t, (uint8_t *)&t534 + 41, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t534 + 42, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t534 + 44, 0);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t534 + 0), t525);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 8), t529);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 9), t531);
                                                                        GM_ST(gm_tc70a9dbbmgkg, ((uint8_t *)&t534 + 16), t532);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 40), t533);
                                                                        gm_b0_1 t535 = gm_f_push_8h1r7s6_3_s8bq5vr((void *)NULL, cx, NULL, t524, &t534);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld62_4;
                                                                        }
                                                                    }
                                                                }
                                                                uint8_t t536 = gm_f_continues_line_2cliit4(&(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l56)));
                                                                gm_l19 = t536;
                                                                gm_b16_8 t537 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                gm_b16_8 t538;
                                                                GM_ST(void *, (uint8_t *)&t538, (void *)(gm_sc8o4oaph9gbr));
                                                                GM_ST(uintptr_t, (uint8_t *)&t538 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t539;
                                                                GM_ST(void *, (uint8_t *)&t539, (void *)(gm_spod3tmkh25up));
                                                                GM_ST(uintptr_t, (uint8_t *)&t539 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t540;
                                                                GM_ST(void *, (uint8_t *)&t540, (void *)(gm_sh40na9qbga3l));
                                                                GM_ST(uintptr_t, (uint8_t *)&t540 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t541;
                                                                GM_ST(void *, (uint8_t *)&t541, (void *)(gm_s2cuflhqkkuaq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t541 + 8, (uintptr_t)(1));
                                                                gm_t0uuhaljsf410 t542;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 0), t538);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 16), t539);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 32), t540);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 48), t541);
                                                                uint8_t t543 = 0;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 0, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 16, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 32, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 48, ((uint8_t *)&t537))) t543 = 1;
                                                                uint8_t t544 = (uint8_t)(t543);
                                                                gm_l20 = t544;
                                                                uint8_t t545 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 35));
                                                                uint8_t t546 = (uint8_t)!t545;
                                                                if (t546) {
                                                                    gm_l23 = ((uint8_t)0);
                                                                }
                                                                gm_b16_8 t547 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                gm_b16_8 t548;
                                                                GM_ST(void *, (uint8_t *)&t548, (void *)(gm_sh40na9qbga3l));
                                                                GM_ST(uintptr_t, (uint8_t *)&t548 + 8, (uintptr_t)(1));
                                                                uint8_t t549 = (gm_eq0iqiubfm7e(((uint8_t *)&t547), ((uint8_t *)&t548)));
                                                                if (t549) {
                                                                    uint8_t t550 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 33));
                                                                    uint8_t t551 = (uint8_t)!t550;
                                                                    gm_l102 = t551;
                                                                } else {
                                                                    gm_l102 = ((uint8_t)0);
                                                                }
                                                            }
                                                            {
                                                                uint8_t t552 = gm_l102;
                                                                gm_l50 = t552;
                                                                uint64_t t553 = gm_l55;
                                                                gm_t8c5h7u09n10a t554;
                                                                GM_ST(uint8_t, (uint8_t *)&t554 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t554 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t554 + 4, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t554 + 0), ((uint8_t)1ULL));
                                                                GM_ST(uint64_t, ((uint8_t *)&t554 + 8), t553);
                                                                gm_l15 = t554;
                                                                goto gm_lb34;
                                                            }
                                                        }
gm_lb45:;
                                                    }
                                                    {
                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 369, 9);
                                                    }
                                                }
gm_lb34:;
                                            }
                                            {
                                                uint8_t t555 = gm_l50;
                                                if (t555) {
                                                    gm_l103 = ((uint8_t)1);
                                                } else {
                                                    uint8_t t556 = gm_l31;
                                                    if (t556) {
                                                        uint8_t t557 = gm_l21;
                                                        gm_l104 = t557;
                                                    } else {
                                                        gm_l104 = ((uint8_t)0);
                                                    }
                                                    uint8_t t558 = gm_l104;
                                                    gm_l103 = t558;
                                                }
                                                uint8_t t559 = gm_l103;
                                                gm_l21 = t559;
                                                goto gm_lb10;
                                            }
                                        }
gm_lb11:;
                                    }
                                    {
                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 292, 5);
                                    }
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
                        {
                            uint64_t t560 = gm_l25;
                            uint64_t t561 = (uint64_t)((uint64_t)t560 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t561;
                        }
                    }
                }
gm_lb7:;
            }
            {
                uint8_t t562 = gm_l13;
                if (t562) {
                    void * t563 = (void *)((uint8_t *)&F.l12);
                    gm_b0_1 t564 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t563, ((uint8_t)10ULL));
                    if (gm_unw.kind) {
                        goto gm_ld62_4;
                    }
                }
                memmove(((uint8_t *)&gm_l72), ((uint8_t *)&F.l12), 40);
            }
        }
        {
            void * t566 = (void *)((uint8_t *)&F.l16);
            gm_f_deinit_ectdopm_2(t566);
        }
        {
            void * t568 = (void *)((uint8_t *)&F.l11);
            gm_f_deinit_p1kmdo2(t568);
        }
        {
            void * t570 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_aii0n0l(t570);
        }
        {
            void * t572 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_26uqnl1(t572);
        }
        goto gm_ls573;
gm_ld62_4:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t575 = (void *)((uint8_t *)&F.l16);
            gm_f_deinit_ectdopm_2(t575);
            gm_unw = gm_saved;
        }
gm_ld62_3:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t577 = (void *)((uint8_t *)&F.l11);
            gm_f_deinit_p1kmdo2(t577);
            gm_unw = gm_saved;
        }
gm_ld62_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t579 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_aii0n0l(t579);
            gm_unw = gm_saved;
        }
gm_ld62_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t581 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_26uqnl1(t581);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls573:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l72), 40);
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
__attribute__((aligned(4))) void gm_f_layout_ufvu3cq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_layout_ufvu3cq F;
    gm_b16_8 gm_l0; /* src */
    gm_b16_8 gm_l1; /* toks */
    uint8_t gm_l3; /* bom */
    uint64_t gm_l4; /* base */
    uint64_t gm_l6; /* prev_end */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    uint8_t gm_l13; /* line_open */
    uint64_t gm_l14; /* nl */
    gm_t8c5h7u09n10a gm_l15; /* prev */
    uint64_t gm_l17; /* cur_base */
    uint64_t gm_l18; /* min_len */
    uint8_t gm_l19; /* cont_next */
    uint8_t gm_l20; /* item_ended */
    uint8_t gm_l21; /* after_lbrace */
    gm_tf5srh4mp4b3i gm_l22; /* line_head */
    uint8_t gm_l23; /* after_chain */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* idx */
    uint8_t gm_l28; /* close_tok */
    uint8_t gm_l29; /* close_brace */
    uint64_t gm_l30; /* k */
    uint8_t gm_l31; /* trailing */
    uint8_t gm_l32; /* first */
    gm_tf5srh4mp4b3i gm_l33; /* head */
    uint64_t gm_l34; /* indent */
    uint64_t gm_l36; /* v */
    uint8_t gm_l38; /* plain_ctx */
    uint8_t gm_l39; /* starts_cont */
    uint8_t gm_l40; /* is_else */
    uint64_t gm_l41; /* h */
    uint8_t gm_l42; /* chain_else */
    uint8_t gm_l43; /* continues */
    gm_tf5srh4mp4b3i gm_l44; /* aligned */
    gm_t2lqu8jsj511d gm_l46; /* v */
    uint64_t gm_l47; /* h */
    uint64_t gm_l48; /* level */
    uint8_t gm_l50; /* lbrace */
    gm_t6j6smj7qoctu gm_l51; /* l */
    gm_b16_8 gm_l52; /* text */
    uint8_t gm_l53; /* prev_ta */
    uint64_t gm_l54; /* p */
    uint64_t gm_l55; /* k */
    uint64_t gm_l57; /* pad */
    uint8_t gm_l58; /* space */
    uint64_t gm_l59; /* p */
    uint8_t gm_l61; /* tight */
    gm_b16_8 gm_l62; /* gap */
    uint64_t gm_l63; /* min_gap */
    uint64_t gm_l64; /* want */
    uint64_t gm_l65; /* have */
    uint8_t gm_l66; /* glued */
    uint64_t gm_l67; /* p */
    void * gm_l68; /* f */
    uint8_t gm_l69; /* brace */
    uint8_t gm_l70; /* chain */
    uint64_t gm_l71; /* h */
    GM_STACK_CHECK(&F, 4122u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij gm_l72;
    uint8_t gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    uint8_t gm_l77;
    uint64_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    uint8_t gm_l81;
    uint8_t gm_l82;
    uint8_t gm_l83;
    uint8_t gm_l84;
    uint8_t gm_l85;
    uint8_t gm_l86;
    uint8_t gm_l87;
    uint8_t gm_l88;
    uint8_t gm_l89;
    uint64_t gm_l90;
    gm_ttlblounidicj gm_l91;
    uint8_t gm_l92;
    uint8_t gm_l93;
    uint64_t gm_l94;
    uint8_t gm_l95;
    uint8_t gm_l96;
    uint8_t gm_l97;
    uint8_t gm_l98;
    uint8_t gm_l99;
    uint8_t gm_l100;
    uint8_t gm_l101;
    uint8_t gm_l102;
    uint8_t gm_l103;
    uint8_t gm_l104;
    {
        {
            {
                gm_b16_8 t63 = gm_l0;
                gm_b16_8 t64 = gm_l1;
                gm_trqfvmjtt4sij t65;
                gm_f_classify_e96658j_sso7d0d((void *)&t65, (void *)NULL, cx, NULL, t63, t64);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l2 = t65;
                gm_b16_8 t66 = gm_l0;
                gm_b16_8 t67;
                GM_ST(void *, (uint8_t *)&t67, (void *)(gm_srh29phg8b30r));
                GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(3));
                uint8_t t68 = gm_f_starts_with_6vvt01e(t66, t67);
                gm_l3 = t68;
                uint8_t t69 = gm_l3;
                if (t69) {
                    gm_l4 = ((uint64_t)3ULL);
                } else {
                    gm_l4 = ((uint64_t)0ULL);
                }
                gm_trqfvmjtt4sij t70;
                gm_f_list_f0gjjbh_4_sso7d0d((void *)&t70, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_1;
                }
                F.l5 = t70;
                uint64_t t71 = gm_l4;
                gm_l6 = t71;
                gm_l8 = ((uint64_t)0ULL);
                uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                gm_l7 = t72;
                {
                    for (;;) {
                        uint64_t t73 = gm_l8;
                        uint64_t t74 = gm_l7;
                        uint8_t t75 = (t73 < t74);
                        if (!t75) {
                            goto gm_lb2;
                        }
                        {
                            {
                                {
                                    uint64_t t76 = gm_l8;
                                    gm_l9 = t76;
                                    {
                                        void * t77 = GM_LD(void *, ((uint8_t *)&F.l2));
                                        uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                        uint64_t t79 = gm_l9;
                                        if ((uintptr_t)t79 >= (uintptr_t)(t78)) gm_trap_index((uintptr_t)t79, t78, gm_srceoep1gquqdsq, 258, 17);
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)t77) + (uintptr_t)t79 * 40), 40);
                                    }
                                    void * t80 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t82 = gm_l6;
                                    uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&F.l10));
                                    uint64_t t84 = (uintptr_t)t82;
                                    uint64_t t85 = (uintptr_t)t83;
                                    if (t84 > t85 || t85 > (uintptr_t)t81) gm_trap_slice(t84, t85, t81, gm_srceoep1gquqdsq, 259, 18);
                                    uint64_t t86 = ((uintptr_t)t83) - (uintptr_t)t82;
                                    gm_b16_8 t87;
                                    GM_ST(void *, (uint8_t *)&t87, (void *)(((uint8_t *)t80 + (uintptr_t)t82 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(t86));
                                    void * t88 = (void *)((uint8_t *)&F.l5);
                                    gm_b0_1 t89 = gm_f_scan_gap_tkq0f9l_sso7d0d((void *)NULL, cx, NULL, t87, t88);
                                    if (gm_unw.kind) {
                                        goto gm_ld62_2;
                                    }
                                    {
                                        void * t90 = (void *)((uint8_t *)&F.l5);
                                        uint64_t t91 = gm_l9;
                                        gm_tj63kbqqj2092 t92;
                                        GM_ST(uint8_t, (uint8_t *)&t92 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t92 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t92 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 16, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 24, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t92 + 32, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)0ULL));
                                        GM_ST(uint64_t, ((uint8_t *)&t92 + 8), t91);
                                        gm_b0_1 t93 = gm_f_push_1e500nc_4_sso7d0d((void *)NULL, cx, NULL, t90, &t92);
                                        if (gm_unw.kind) {
                                            goto gm_ld62_2;
                                        }
                                    }
                                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                    gm_l6 = t94;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 257, 5);
                            }
gm_lb5:;
                        }
gm_lb4:;
                        uint64_t t95 = gm_l8;
                        uint64_t t96 = (uint64_t)((uint64_t)t95 + (uint64_t)((uint64_t)1ULL));
                        gm_l8 = t96;
                    }
                }
gm_lb2:;
                void * t97 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t99 = gm_l6;
                uint64_t t100 = (uintptr_t)t99;
                uint64_t t101 = (uintptr_t)t98;
                if (t100 > t101 || t101 > (uintptr_t)t98) gm_trap_slice(t100, t101, t98, gm_srceoep1gquqdsq, 263, 14);
                uint64_t t102 = ((uintptr_t)t98) - (uintptr_t)t99;
                gm_b16_8 t103;
                GM_ST(void *, (uint8_t *)&t103, (void *)(((uint8_t *)t97 + (uintptr_t)t99 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t103 + 8, (uintptr_t)(t102));
                void * t104 = (void *)((uint8_t *)&F.l5);
                gm_b0_1 t105 = gm_f_scan_gap_tkq0f9l_sso7d0d((void *)NULL, cx, NULL, t103, t104);
                if (gm_unw.kind) {
                    goto gm_ld62_2;
                }
            }
            {
                gm_t4c7ipjj9s3fp t106;
                gm_f_hash_map_ss6fp5u_sso7d0d((void *)&t106, (void *)NULL, cx, NULL, ((uint64_t)11400714819323198485ULL));
                if (gm_unw.kind) {
                    goto gm_ld62_2;
                }
                F.l11 = t106;
                gm_trqfvmjtt4sij t107;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t107, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_3;
                }
                F.l12 = t107;
                uint8_t t108 = gm_l3;
                if (t108) {
                    void * t109 = (void *)((uint8_t *)&F.l12);
                    gm_b16_8 t110;
                    GM_ST(void *, (uint8_t *)&t110, (void *)(gm_srh29phg8b30r));
                    GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(3));
                    gm_b0_1 t111 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t109, t110);
                    if (gm_unw.kind) {
                        goto gm_ld62_3;
                    }
                }
                gm_l13 = ((uint8_t)0);
                gm_l14 = ((uint64_t)0ULL);
                gm_t8c5h7u09n10a t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)0ULL));
                gm_l15 = t112;
                gm_trqfvmjtt4sij t113;
                gm_f_list_g3vmkan_3_sso7d0d((void *)&t113, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_ld62_3;
                }
                F.l16 = t113;
                gm_l17 = ((uint64_t)0ULL);
                gm_l18 = ((uint64_t)0ULL);
                gm_l19 = ((uint8_t)0);
                gm_l20 = ((uint8_t)0);
                gm_l21 = ((uint8_t)0);
                gm_tf5srh4mp4b3i t114;
                memset(&t114, 0, sizeof t114);
                gm_l22 = t114;
                gm_l23 = ((uint8_t)0);
                gm_l25 = ((uint64_t)0ULL);
                uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                gm_l24 = t115;
                {
                    for (;;) {
                        {
                            uint64_t t116 = gm_l25;
                            uint64_t t117 = gm_l24;
                            uint8_t t118 = (t116 < t117);
                            if (!t118) {
                                goto gm_lb7;
                            }
                            {
                                {
                                    {
                                        {
                                            {
                                                uint64_t t119 = gm_l25;
                                                gm_l26 = t119;
                                                void * t120 = GM_LD(void *, ((uint8_t *)&F.l5));
                                                uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)&F.l5) + 8));
                                                uint64_t t122 = gm_l26;
                                                if ((uintptr_t)t122 >= (uintptr_t)(t121)) gm_trap_index((uintptr_t)t122, t121, gm_srceoep1gquqdsq, 293, 17);
                                                memmove(((uint8_t *)&F.l27), (((uint8_t *)t120) + (uintptr_t)t122 * 40), 40);
                                                gm_tj63kbqqj2092 t123 = GM_LD(gm_tj63kbqqj2092, ((uint8_t *)&F.l27));
                                                uint8_t t124 = GM_LD(uint8_t, (((uint8_t *)&t123) + 0));
                                                uint8_t t125 = (uint8_t)((t124 == ((uint8_t)2ULL)));
                                                gm_tj63kbqqj2092 t126;
                                                memset(&t126, 0, sizeof t126);
                                                GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)2ULL));
                                                if (t125) {
                                                    uint64_t t127 = gm_l14;
                                                    uint64_t r128; bool o129 = __builtin_add_overflow(t127, ((uint64_t)1ULL), &r128);
                                                    if (o129) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 295, 13);
                                                    uint64_t t130 = r128;
                                                    gm_l14 = t130;
                                                    goto gm_lb9;
                                                }
                                                gm_l28 = ((uint8_t)0);
                                                gm_l29 = ((uint8_t)0);
                                                {
                                                    {
                                                        uint8_t t131 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                        uint8_t t132 = (uint8_t)(t131 == ((uint8_t)0ULL));
                                                        if (!t132) {
                                                            goto gm_lb13;
                                                        }
                                                        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                        gm_l30 = t133;
                                                        void * t134 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                        uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                        uint64_t t136 = gm_l30;
                                                        if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srceoep1gquqdsq, 301, 25);
                                                        uint8_t t137 = GM_LD(uint8_t, ((((uint8_t *)t134) + (uintptr_t)t136 * 40) + 35));
                                                        gm_l28 = t137;
                                                        uint8_t t138 = gm_l28;
                                                        if (t138) {
                                                            void * t139 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                            uint64_t t141 = gm_l30;
                                                            if ((uintptr_t)t141 >= (uintptr_t)(t140)) gm_trap_index((uintptr_t)t141, t140, gm_srceoep1gquqdsq, 302, 41);
                                                            gm_b16_8 t142 = GM_LD(gm_b16_8, ((((uint8_t *)t139) + (uintptr_t)t141 * 40) + 16));
                                                            gm_b16_8 t143;
                                                            GM_ST(void *, (uint8_t *)&t143, (void *)(gm_s2cuflhqkkuaq));
                                                            GM_ST(uintptr_t, (uint8_t *)&t143 + 8, (uintptr_t)(1));
                                                            uint8_t t144 = (gm_eq0iqiubfm7e(((uint8_t *)&t142), ((uint8_t *)&t143)));
                                                            gm_l73 = t144;
                                                        } else {
                                                            gm_l73 = ((uint8_t)0);
                                                        }
                                                        uint8_t t145 = gm_l73;
                                                        gm_l29 = t145;
                                                        goto gm_lb12;
                                                    }
gm_lb13:;
                                                }
gm_lb12:;
                                                uint8_t t146 = gm_l13;
                                                if (t146) {
                                                    uint64_t t147 = gm_l14;
                                                    uint8_t t148 = ((t147 == ((uint64_t)0ULL)));
                                                    gm_l75 = t148;
                                                } else {
                                                    gm_l75 = ((uint8_t)0);
                                                }
                                                uint8_t t149 = gm_l75;
                                                if (t149) {
                                                    {
                                                        {
                                                            uint8_t t150 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t151 = (uint8_t)(t150 == ((uint8_t)3ULL));
                                                            if (!t151) {
                                                                goto gm_lb15;
                                                            }
                                                            gm_l76 = ((uint8_t)1);
                                                            goto gm_lb14;
                                                        }
gm_lb15:;
                                                        {
                                                            gm_l76 = ((uint8_t)0);
                                                            goto gm_lb14;
                                                        }
gm_lb16:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 304, 47);
                                                    }
gm_lb14:;
                                                    uint8_t t152 = gm_l76;
                                                    gm_l74 = t152;
                                                } else {
                                                    gm_l74 = ((uint8_t)0);
                                                }
                                            }
                                            {
                                                uint8_t t153 = gm_l74;
                                                gm_l31 = t153;
                                                {
                                                    {
                                                        uint64_t t154 = gm_l14;
                                                        uint8_t t155 = (t154 > ((uint64_t)0ULL));
                                                        if (!t155) {
                                                            goto gm_lb18;
                                                        }
                                                        uint8_t t156 = gm_l13;
                                                        if (!t156) {
                                                            goto gm_lb18;
                                                        }
                                                        void * t157 = (void *)((uint8_t *)&F.l12);
                                                        gm_b0_1 t158 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t157, ((uint8_t)10ULL));
                                                        if (gm_unw.kind) {
                                                            goto gm_ld62_4;
                                                        }
                                                        {
                                                            {
                                                                uint64_t t159 = gm_l14;
                                                                uint8_t t160 = (t159 >= ((uint64_t)2ULL));
                                                                if (!t160) {
                                                                    goto gm_lb20;
                                                                }
                                                                uint8_t t161 = gm_l21;
                                                                uint8_t t162 = (uint8_t)!t161;
                                                                if (!t162) {
                                                                    goto gm_lb20;
                                                                }
                                                                uint8_t t163 = gm_l29;
                                                                uint8_t t164 = (uint8_t)!t163;
                                                                if (!t164) {
                                                                    goto gm_lb20;
                                                                }
                                                                void * t165 = (void *)((uint8_t *)&F.l12);
                                                                gm_b0_1 t166 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t165, ((uint8_t)10ULL));
                                                                if (gm_unw.kind) {
                                                                    goto gm_ld62_4;
                                                                }
                                                                goto gm_lb19;
                                                            }
gm_lb20:;
                                                        }
gm_lb19:;
                                                        gm_l13 = ((uint8_t)0);
                                                        goto gm_lb17;
                                                    }
gm_lb18:;
                                                }
gm_lb17:;
                                                gm_l14 = ((uint64_t)0ULL);
                                                uint8_t t167 = gm_l13;
                                                uint8_t t168 = (uint8_t)!t167;
                                                gm_l32 = t168;
                                                uint8_t t169 = gm_l32;
                                                if (t169) {
                                                    gm_b16_8 t170 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                                    gm_b16_8 t171 = GM_LD(gm_b16_8, ((uint8_t *)&t170));
                                                    uint64_t t172 = gm_l26;
                                                    gm_tf5srh4mp4b3i t173 = gm_f_next_tok_qap88op(t171, t172);
                                                    gm_l33 = t173;
                                                    gm_tf5srh4mp4b3i t174 = gm_l33;
                                                    gm_l22 = t174;
                                                    gm_l34 = ((uint64_t)0ULL);
                                                    uint8_t t175 = gm_l28;
                                                    if (t175) {
                                                        void * t176 = (void *)((uint8_t *)&F.l16);
                                                        gm_f_pop_f3uajlg_3((void *)&F.l35, t176);
                                                        gm_l23 = ((uint8_t)0);
                                                        gm_l36 = ((uint64_t)0ULL);
                                                        {
                                                            {
                                                                uint8_t t177 = (uint8_t)((((uint8_t *)&F.l35))[48] != 0);
                                                                if (!t177) {
                                                                    goto gm_lb22;
                                                                }
                                                                memmove(((uint8_t *)&F.l37), ((uint8_t *)&F.l35), 48);
                                                                uint8_t t178 = GM_LD(uint8_t, (((uint8_t *)&F.l37) + 40));
                                                                if (t178) {
                                                                    uint8_t t179 = gm_l29;
                                                                    gm_l77 = t179;
                                                                } else {
                                                                    gm_l77 = ((uint8_t)0);
                                                                }
                                                                uint8_t t180 = gm_l77;
                                                                gm_l23 = t180;
                                                                uint64_t t181 = GM_LD(uint64_t, ((uint8_t *)&F.l37));
                                                                gm_l36 = t181;
                                                                goto gm_lb21;
                                                            }
gm_lb22:;
                                                        }
gm_lb21:;
                                                        uint64_t t182 = gm_l36;
                                                        gm_l17 = t182;
                                                        uint64_t t183 = gm_l36;
                                                        uint64_t r184; bool o185 = __builtin_mul_overflow(t183, ((uint64_t)4ULL), &r184);
                                                        if (o185) gm_trap("integer overflow in `*`", gm_srceoep1gquqdsq, 325, 26);
                                                        uint64_t t186 = r184;
                                                        gm_l34 = t186;
                                                    } else {
                                                        uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t188 = (t187 > ((uint64_t)0ULL));
                                                        if (t188) {
                                                            void * t189 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t190 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t191 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x194 = t191;
                                                            uint64_t r192 = (uint64_t)(x194 - ((uint64_t)1ULL)); bool o193 = r192 > x194;
                                                            if (o193) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 327, 54);
                                                            uint64_t t195 = r192;
                                                            if ((uintptr_t)t195 >= (uintptr_t)(t190)) gm_trap_index((uintptr_t)t195, t190, gm_srceoep1gquqdsq, 327, 48);
                                                            uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)t189) + (uintptr_t)t195 * 48));
                                                            uint64_t r197; bool o198 = __builtin_add_overflow(t196, ((uint64_t)1ULL), &r197);
                                                            if (o198) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 327, 48);
                                                            uint64_t t199 = r197;
                                                            gm_l78 = t199;
                                                        } else {
                                                            gm_l78 = ((uint64_t)0ULL);
                                                        }
                                                        uint64_t t200 = gm_l78;
                                                        gm_l17 = t200;
                                                        uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t202 = ((t201 == ((uint64_t)0ULL)));
                                                        if (t202) {
                                                            gm_l79 = ((uint8_t)1);
                                                        } else {
                                                            void * t203 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t204 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t205 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x208 = t205;
                                                            uint64_t r206 = (uint64_t)(x208 - ((uint64_t)1ULL)); bool o207 = r206 > x208;
                                                            if (o207) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 328, 54);
                                                            uint64_t t209 = r206;
                                                            if ((uintptr_t)t209 >= (uintptr_t)(t204)) gm_trap_index((uintptr_t)t209, t204, gm_srceoep1gquqdsq, 328, 48);
                                                            uint8_t t210 = GM_LD(uint8_t, ((((uint8_t *)t203) + (uintptr_t)t209 * 48) + 8));
                                                            gm_l79 = t210;
                                                        }
                                                        uint8_t t211 = gm_l79;
                                                        gm_l38 = t211;
                                                        gm_l39 = ((uint8_t)0);
                                                        gm_l40 = ((uint8_t)0);
                                                        {
                                                            {
                                                                uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                                                                if (!t212) {
                                                                    goto gm_lb24;
                                                                }
                                                                uint64_t t213 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                                gm_l41 = t213;
                                                                void * t214 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t215 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t216 = gm_l41;
                                                                if ((uintptr_t)t216 >= (uintptr_t)(t215)) gm_trap_index((uintptr_t)t216, t215, gm_srceoep1gquqdsq, 332, 35);
                                                                gm_b16_8 t217 = GM_LD(gm_b16_8, ((((uint8_t *)t214) + (uintptr_t)t216 * 40) + 16));
                                                                gm_b16_8 t218;
                                                                GM_ST(void *, (uint8_t *)&t218, (void *)(gm_s920dpvvv6cej));
                                                                GM_ST(uintptr_t, (uint8_t *)&t218 + 8, (uintptr_t)(3));
                                                                gm_b16_8 t219;
                                                                GM_ST(void *, (uint8_t *)&t219, (void *)(gm_spi47lg4tr80j));
                                                                GM_ST(uintptr_t, (uint8_t *)&t219 + 8, (uintptr_t)(2));
                                                                gm_b16_8 t220;
                                                                GM_ST(void *, (uint8_t *)&t220, (void *)(gm_s9es2tos1bhfp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t220 + 8, (uintptr_t)(4));
                                                                gm_tfeab279c16rr t221;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 0), t218);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 16), t219);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t221 + 32), t220);
                                                                uint8_t t222 = 0;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 0, ((uint8_t *)&t217))) t222 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 16, ((uint8_t *)&t217))) t222 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t221) + 32, ((uint8_t *)&t217))) t222 = 1;
                                                                uint8_t t223 = (uint8_t)(t222);
                                                                if (t223) {
                                                                    gm_l80 = ((uint8_t)1);
                                                                } else {
                                                                    gm_b16_8 t224 = gm_l0;
                                                                    void * t225 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                    uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                    uint64_t t227 = gm_l41;
                                                                    if ((uintptr_t)t227 >= (uintptr_t)(t226)) gm_trap_index((uintptr_t)t227, t226, gm_srceoep1gquqdsq, 333, 52);
                                                                    uint8_t t228 = gm_f_continues_with_name_ejtvq2k(t224, &(*(gm_t88jm1dgsmkjs *)(((uint8_t *)t225) + (uintptr_t)t227 * 40)));
                                                                    if (t228) {
                                                                        gm_l82 = ((uint8_t)1);
                                                                    } else {
                                                                        void * t229 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                        uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                        uint64_t t231 = gm_l41;
                                                                        if ((uintptr_t)t231 >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)t231, t230, gm_srceoep1gquqdsq, 333, 86);
                                                                        uint8_t t232 = gm_f_starts_with_operator_e41epnv(&(*(gm_t88jm1dgsmkjs *)(((uint8_t *)t229) + (uintptr_t)t231 * 40)));
                                                                        gm_l82 = t232;
                                                                    }
                                                                    uint8_t t233 = gm_l82;
                                                                    if (t233) {
                                                                        uint8_t t234 = gm_l20;
                                                                        uint8_t t235 = (uint8_t)!t234;
                                                                        gm_l81 = t235;
                                                                    } else {
                                                                        gm_l81 = ((uint8_t)0);
                                                                    }
                                                                    uint8_t t236 = gm_l81;
                                                                    gm_l80 = t236;
                                                                }
                                                                uint8_t t237 = gm_l80;
                                                                gm_l39 = t237;
                                                                void * t238 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t239 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t240 = gm_l41;
                                                                if ((uintptr_t)t240 >= (uintptr_t)(t239)) gm_trap_index((uintptr_t)t240, t239, gm_srceoep1gquqdsq, 334, 31);
                                                                gm_b16_8 t241 = GM_LD(gm_b16_8, ((((uint8_t *)t238) + (uintptr_t)t240 * 40) + 16));
                                                                gm_b16_8 t242;
                                                                GM_ST(void *, (uint8_t *)&t242, (void *)(gm_s9es2tos1bhfp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t242 + 8, (uintptr_t)(4));
                                                                uint8_t t243 = (gm_eq0iqiubfm7e(((uint8_t *)&t241), ((uint8_t *)&t242)));
                                                                gm_l40 = t243;
                                                                goto gm_lb23;
                                                            }
gm_lb24:;
                                                        }
gm_lb23:;
                                                        uint8_t t244 = gm_l23;
                                                        if (t244) {
                                                            {
                                                                {
                                                                    uint8_t t245 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                                    uint8_t t246 = (uint8_t)(t245 == ((uint8_t)0ULL));
                                                                    if (!t246) {
                                                                        goto gm_lb26;
                                                                    }
                                                                    gm_l85 = ((uint8_t)1);
                                                                    goto gm_lb25;
                                                                }
gm_lb26:;
                                                                {
                                                                    gm_l85 = ((uint8_t)0);
                                                                    goto gm_lb25;
                                                                }
gm_lb27:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 336, 47);
                                                            }
gm_lb25:;
                                                            uint8_t t247 = gm_l85;
                                                            gm_l84 = t247;
                                                        } else {
                                                            gm_l84 = ((uint8_t)0);
                                                        }
                                                        uint8_t t248 = gm_l84;
                                                        if (t248) {
                                                            uint8_t t249 = gm_l40;
                                                            gm_l83 = t249;
                                                        } else {
                                                            gm_l83 = ((uint8_t)0);
                                                        }
                                                        uint8_t t250 = gm_l83;
                                                        gm_l42 = t250;
                                                        uint8_t t251 = gm_l38;
                                                        if (t251) {
                                                            uint8_t t252 = gm_l42;
                                                            uint8_t t253 = (uint8_t)!t252;
                                                            gm_l88 = t253;
                                                        } else {
                                                            gm_l88 = ((uint8_t)0);
                                                        }
                                                        uint8_t t254 = gm_l88;
                                                        if (t254) {
                                                            uint8_t t255 = gm_l21;
                                                            uint8_t t256 = (uint8_t)!t255;
                                                            gm_l87 = t256;
                                                        } else {
                                                            gm_l87 = ((uint8_t)0);
                                                        }
                                                        uint8_t t257 = gm_l87;
                                                        if (t257) {
                                                            uint8_t t258 = gm_l19;
                                                            if (t258) {
                                                                gm_l89 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t259 = gm_l39;
                                                                gm_l89 = t259;
                                                            }
                                                            uint8_t t260 = gm_l89;
                                                            gm_l86 = t260;
                                                        } else {
                                                            gm_l86 = ((uint8_t)0);
                                                        }
                                                        uint8_t t261 = gm_l86;
                                                        gm_l43 = t261;
                                                        gm_tf5srh4mp4b3i t262;
                                                        memset(&t262, 0, sizeof t262);
                                                        gm_l44 = t262;
                                                        uint64_t t263 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                        uint8_t t264 = (t263 > ((uint64_t)0ULL));
                                                        if (t264) {
                                                            void * t265 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                            uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                            uint64_t x270 = t267;
                                                            uint64_t r268 = (uint64_t)(x270 - ((uint64_t)1ULL)); bool o269 = r268 > x270;
                                                            if (o269) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 342, 32);
                                                            uint64_t t271 = r268;
                                                            if ((uintptr_t)t271 >= (uintptr_t)(t266)) gm_trap_index((uintptr_t)t271, t266, gm_srceoep1gquqdsq, 342, 26);
                                                            memmove(((uint8_t *)&F.l45), (((uint8_t *)t265) + (uintptr_t)t271 * 48), 48);
                                                            uint8_t t272 = GM_LD(uint8_t, (((uint8_t *)&F.l45) + 9));
                                                            if (t272) {
                                                                {
                                                                    {
                                                                        uint8_t t273 = (uint8_t)(((((uint8_t *)&F.l45) + 16))[16] != 0);
                                                                        if (!t273) {
                                                                            goto gm_lb29;
                                                                        }
                                                                        gm_t2lqu8jsj511d t274 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)&F.l45) + 16));
                                                                        gm_l46 = t274;
                                                                        {
                                                                            {
                                                                                uint8_t t275 = (uint8_t)((((uint8_t *)&gm_l33))[8] != 0);
                                                                                if (!t275) {
                                                                                    goto gm_lb31;
                                                                                }
                                                                                uint64_t t276 = GM_LD(uint64_t, ((uint8_t *)&gm_l33));
                                                                                gm_l47 = t276;
                                                                                gm_b16_8 t277 = gm_l0;
                                                                                void * t278 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                uint64_t t280 = gm_l47;
                                                                                if ((uintptr_t)t280 >= (uintptr_t)(t279)) gm_trap_index((uintptr_t)t280, t279, gm_srceoep1gquqdsq, 346, 48);
                                                                                uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)t278) + (uintptr_t)t280 * 40));
                                                                                uint64_t t282 = gm_f_column_r91o38o(t277, t281);
                                                                                uint64_t t283 = GM_LD(uint64_t, ((uint8_t *)&gm_l46));
                                                                                uint8_t t284 = ((t282 == t283));
                                                                                if (t284) {
                                                                                    uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                                                                    gm_tf5srh4mp4b3i t286;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t286 + 9, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t286 + 10, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t286 + 12, 0);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t286), t285);
                                                                                    ((uint8_t *)&t286)[8] = 1;
                                                                                    gm_l44 = t286;
                                                                                }
                                                                                goto gm_lb30;
                                                                            }
gm_lb31:;
                                                                        }
gm_lb30:;
                                                                        goto gm_lb28;
                                                                    }
gm_lb29:;
                                                                }
gm_lb28:;
                                                            }
                                                        }
                                                        uint64_t t287 = gm_l17;
                                                        gm_l48 = t287;
                                                        uint8_t t288 = gm_l43;
                                                        if (t288) {
                                                            uint64_t t289 = gm_l48;
                                                            uint64_t r290; bool o291 = __builtin_add_overflow(t289, ((uint64_t)1ULL), &r290);
                                                            if (o291) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 352, 32);
                                                            uint64_t t292 = r290;
                                                            gm_l48 = t292;
                                                        }
                                                        uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l44))[8] != 0);
                                                        if (t293) {
                                                            uint64_t t294 = GM_LD(uint64_t, ((uint8_t *)&gm_l44));
                                                            gm_l90 = t294;
                                                        } else {
                                                            uint64_t t295 = gm_l48;
                                                            uint64_t r296; bool o297 = __builtin_mul_overflow(t295, ((uint64_t)4ULL), &r296);
                                                            if (o297) gm_trap("integer overflow in `*`", gm_srceoep1gquqdsq, 353, 37);
                                                            uint64_t t298 = r296;
                                                            gm_l90 = t298;
                                                        }
                                                        uint64_t t299 = gm_l90;
                                                        gm_l34 = t299;
                                                    }
                                                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                    gm_l18 = t300;
                                                    void * t301 = (void *)((uint8_t *)&F.l12);
                                                    uint64_t t302 = gm_l34;
                                                    gm_b0_1 t303 = gm_f_push_spaces_732bua4_sso7d0d((void *)NULL, cx, NULL, t301, t302);
                                                    if (gm_unw.kind) {
                                                        goto gm_ld62_4;
                                                    }
                                                    gm_l13 = ((uint8_t)1);
                                                    gm_t8c5h7u09n10a t304;
                                                    GM_ST(uint8_t, (uint8_t *)&t304 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t304 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t304 + 8, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t304 + 0), ((uint8_t)0ULL));
                                                    gm_l15 = t304;
                                                } else {
                                                    uint8_t t305 = gm_l28;
                                                    if (t305) {
                                                        {
                                                            {
                                                                {
                                                                    void * t306 = (void *)((uint8_t *)&F.l16);
                                                                    gm_f_pop_f3uajlg_3((void *)&gm_l91, t306);
                                                                }
                                                                uint8_t t307 = (uint8_t)((((uint8_t *)&gm_l91))[48] != 0);
                                                                if (!t307) {
                                                                    goto gm_lb33;
                                                                }
                                                                {
                                                                    memmove(((uint8_t *)&F.l49), ((uint8_t *)&gm_l91), 48);
                                                                }
                                                                uint8_t t308 = GM_LD(uint8_t, (((uint8_t *)&F.l49) + 40));
                                                                if (t308) {
                                                                    uint8_t t309 = gm_l29;
                                                                    gm_l92 = t309;
                                                                } else {
                                                                    gm_l92 = ((uint8_t)0);
                                                                }
                                                                uint8_t t310 = gm_l92;
                                                                gm_l23 = t310;
                                                                uint64_t t311 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                uint64_t t312 = gm_l18;
                                                                uint8_t t313 = (t311 < t312);
                                                                if (t313) {
                                                                    uint64_t t314 = GM_LD(uint64_t, ((uint8_t *)&F.l49));
                                                                    gm_l17 = t314;
                                                                    uint64_t t315 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                    gm_l18 = t315;
                                                                }
                                                                goto gm_lb32;
                                                            }
gm_lb33:;
                                                        }
gm_lb32:;
                                                    }
                                                }
                                            }
                                            {
                                                gm_l50 = ((uint8_t)0);
                                                {
                                                    {
                                                        {
                                                            uint8_t t316 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t317 = (uint8_t)(t316 == ((uint8_t)2ULL));
                                                            if (!t317) {
                                                                goto gm_lb35;
                                                            }
                                                            goto gm_lb34;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t318 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t319 = (uint8_t)(t318 == ((uint8_t)1ULL));
                                                            if (!t319) {
                                                                goto gm_lb36;
                                                            }
                                                            void * t320 = (void *)((uint8_t *)&F.l12);
                                                            gm_b0_1 t321 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t320, ((uint8_t)59ULL));
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t322;
                                                            GM_ST(uint8_t, (uint8_t *)&t322 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t322 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t322 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t322;
                                                            gm_l19 = ((uint8_t)0);
                                                            gm_l20 = ((uint8_t)1);
                                                            goto gm_lb34;
                                                        }
gm_lb36:;
                                                        {
                                                            uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t324 = (uint8_t)(t323 == ((uint8_t)3ULL));
                                                            if (!t324) {
                                                                goto gm_lb37;
                                                            }
                                                            memmove(((uint8_t *)&gm_l51), (((uint8_t *)&F.l27) + 8), 32);
                                                            uint8_t t325 = gm_l32;
                                                            uint8_t t326 = (uint8_t)!t325;
                                                            if (t326) {
                                                                {
                                                                    {
                                                                        uint64_t t327 = GM_LD(uint64_t, ((((uint8_t *)&gm_l51) + 16) + 8));
                                                                        uint8_t t328 = (t327 > ((uint64_t)0ULL));
                                                                        if (!t328) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        gm_b16_8 t329 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
                                                                        uint8_t t330 = gm_f_only_spaces_bvta5sq(t329);
                                                                        if (!t330) {
                                                                            goto gm_lb39;
                                                                        }
                                                                        void * t331 = (void *)((uint8_t *)&F.l12);
                                                                        gm_b16_8 t332 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l51) + 16));
                                                                        gm_b0_1 t333 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t331, t332);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld62_4;
                                                                        }
                                                                        goto gm_lb38;
                                                                    }
gm_lb39:;
                                                                    void * t334 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b0_1 t335 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t334, ((uint8_t)32ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
gm_lb38:;
                                                            }
                                                            void * t336 = (void *)((uint8_t *)&F.l12);
                                                            gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                                            gm_b0_1 t338 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t336, t337);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t339;
                                                            GM_ST(uint8_t, (uint8_t *)&t339 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t339 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t339 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t339 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t339 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t339;
                                                            goto gm_lb34;
                                                        }
gm_lb37:;
                                                        {
                                                            uint8_t t340 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                            uint8_t t341 = (uint8_t)(t340 == ((uint8_t)4ULL));
                                                            if (!t341) {
                                                                goto gm_lb40;
                                                            }
                                                            gm_b16_8 t342 = GM_LD(gm_b16_8, (((uint8_t *)&F.l27) + 8));
                                                            gm_l52 = t342;
                                                            gm_l53 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                    uint8_t t344 = (uint8_t)(t343 == ((uint8_t)1ULL));
                                                                    if (!t344) {
                                                                        goto gm_lb42;
                                                                    }
                                                                    uint64_t t345 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                    gm_l54 = t345;
                                                                    void * t346 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                    uint64_t t347 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                    uint64_t t348 = gm_l54;
                                                                    if ((uintptr_t)t348 >= (uintptr_t)(t347)) gm_trap_index((uintptr_t)t348, t347, gm_srceoep1gquqdsq, 390, 47);
                                                                    uint8_t t349 = GM_LD(uint8_t, ((((uint8_t *)t346) + (uintptr_t)t348 * 40) + 33));
                                                                    gm_l53 = t349;
                                                                    goto gm_lb41;
                                                                }
gm_lb42:;
                                                            }
gm_lb41:;
                                                            {
                                                                {
                                                                    uint8_t t350 = gm_l32;
                                                                    uint8_t t351 = (uint8_t)!t350;
                                                                    if (!t351) {
                                                                        goto gm_lb44;
                                                                    }
                                                                    uint8_t t352 = gm_l53;
                                                                    uint8_t t353 = (uint8_t)!t352;
                                                                    if (!t353) {
                                                                        goto gm_lb44;
                                                                    }
                                                                    void * t354 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b0_1 t355 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t354, ((uint8_t)32ULL));
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                    goto gm_lb43;
                                                                }
gm_lb44:;
                                                            }
gm_lb43:;
                                                            void * t356 = (void *)((uint8_t *)&F.l12);
                                                            gm_b16_8 t357 = gm_l52;
                                                            gm_b16_8 t358;
                                                            GM_ST(void *, (uint8_t *)&t358, (void *)(gm_skmt2kt2p7v0u));
                                                            GM_ST(uintptr_t, (uint8_t *)&t358 + 8, (uintptr_t)(2));
                                                            gm_b16_8 t359;
                                                            GM_ST(void *, (uint8_t *)&t359, (void *)(gm_so514oj5nbhcu));
                                                            GM_ST(uintptr_t, (uint8_t *)&t359 + 8, (uintptr_t)(1));
                                                            gm_b0_1 t360 = gm_f_replace_lf6hcmn_sso7d0d((void *)NULL, cx, NULL, t356, t357, t358, t359);
                                                            if (gm_unw.kind) {
                                                                goto gm_ld62_4;
                                                            }
                                                            gm_t8c5h7u09n10a t361;
                                                            GM_ST(uint8_t, (uint8_t *)&t361 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t361 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t361 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t361 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t361 + 0), ((uint8_t)2ULL));
                                                            gm_l15 = t361;
                                                            goto gm_lb34;
                                                        }
gm_lb40:;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                uint8_t t362 = GM_LD(uint8_t, (((uint8_t *)&F.l27) + 0));
                                                                uint8_t t363 = (uint8_t)(t362 == ((uint8_t)0ULL));
                                                                if (!t363) {
                                                                    goto gm_lb45;
                                                                }
                                                                uint64_t t364 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
                                                                gm_l55 = t364;
                                                                void * t365 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t366 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                uint64_t t367 = gm_l55;
                                                                if ((uintptr_t)t367 >= (uintptr_t)(t366)) gm_trap_index((uintptr_t)t367, t366, gm_srceoep1gquqdsq, 397, 25);
                                                                memmove(((uint8_t *)&F.l56), (((uint8_t *)t365) + (uintptr_t)t367 * 40), 40);
                                                                gm_l57 = ((uint64_t)1ULL);
                                                                gm_l58 = ((uint8_t)0);
                                                                {
                                                                    {
                                                                        uint8_t t368 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t369 = (uint8_t)(t368 == ((uint8_t)0ULL));
                                                                        if (!t369) {
                                                                            goto gm_lb47;
                                                                        }
                                                                        goto gm_lb46;
                                                                    }
gm_lb47:;
                                                                    {
                                                                        uint8_t t370 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t371 = (uint8_t)(t370 == ((uint8_t)1ULL));
                                                                        if (!t371) {
                                                                            goto gm_lb48;
                                                                        }
                                                                        uint64_t t372 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                        gm_l59 = t372;
                                                                        {
                                                                            void * t373 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                            uint64_t t375 = gm_l59;
                                                                            if ((uintptr_t)t375 >= (uintptr_t)(t374)) gm_trap_index((uintptr_t)t375, t374, gm_srceoep1gquqdsq, 403, 34);
                                                                            memmove(((uint8_t *)&F.l60), (((uint8_t *)t373) + (uintptr_t)t375 * 40), 40);
                                                                        }
                                                                        uint8_t t376 = GM_LD(uint8_t, (((uint8_t *)&F.l60) + 33));
                                                                        if (t376) {
                                                                            gm_l93 = ((uint8_t)1);
                                                                        } else {
                                                                            uint8_t t377 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 32));
                                                                            gm_l93 = t377;
                                                                        }
                                                                        uint8_t t378 = gm_l93;
                                                                        gm_l61 = t378;
                                                                        void * t379 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                        uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                        uint64_t t381 = GM_LD(uint64_t, (((uint8_t *)&F.l60) + 8));
                                                                        uint64_t t382 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                        uint64_t t383 = (uintptr_t)t381;
                                                                        uint64_t t384 = (uintptr_t)t382;
                                                                        if (t383 > t384 || t384 > (uintptr_t)t380) gm_trap_slice(t383, t384, t380, gm_srceoep1gquqdsq, 405, 32);
                                                                        uint64_t t385 = ((uintptr_t)t382) - (uintptr_t)t381;
                                                                        gm_b16_8 t386;
                                                                        GM_ST(void *, (uint8_t *)&t386, (void *)(((uint8_t *)t379 + (uintptr_t)t381 * 1)));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t386 + 8, (uintptr_t)(t385));
                                                                        gm_l62 = t386;
                                                                        {
                                                                            gm_b16_8 t387 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                            gm_b16_8 t388;
                                                                            GM_ST(void *, (uint8_t *)&t388, (void *)(gm_ss67f0gmfen1m));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t388 + 8, (uintptr_t)(2));
                                                                            gm_b16_8 t389;
                                                                            GM_ST(void *, (uint8_t *)&t389, (void *)(gm_sm8obe455p2d9));
                                                                            GM_ST(uintptr_t, (uint8_t *)&t389 + 8, (uintptr_t)(2));
                                                                            gm_t6j6smj7qoctu t390;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t390 + 0), t388);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t390 + 16), t389);
                                                                            uint8_t t391 = 0;
                                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t390) + 0, ((uint8_t *)&t387))) t391 = 1;
                                                                            if (gm_eq0iqiubfm7e(((uint8_t *)&t390) + 16, ((uint8_t *)&t387))) t391 = 1;
                                                                            uint8_t t392 = (uint8_t)(t391);
                                                                            if (t392) {
                                                                                gm_l63 = ((uint64_t)1ULL);
                                                                            } else {
                                                                                gm_l63 = ((uint64_t)2ULL);
                                                                            }
                                                                        }
                                                                        {
                                                                            {
                                                                                uint8_t t393 = gm_l61;
                                                                                uint8_t t394 = (uint8_t)!t393;
                                                                                if (!t394) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                uint64_t t395 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                                uint64_t t396 = gm_l63;
                                                                                uint8_t t397 = (t395 >= t396);
                                                                                if (!t397) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                gm_b16_8 t398 = gm_l62;
                                                                                uint8_t t399 = gm_f_only_spaces_bvta5sq(t398);
                                                                                if (!t399) {
                                                                                    goto gm_lb50;
                                                                                }
                                                                                {
                                                                                    gm_b16_8 t400 = gm_l0;
                                                                                    uint8_t t401 = gm_f_keeps_padding_m0v49h1(t400, &(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l60)), &(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l56)));
                                                                                    if (!t401) {
                                                                                        goto gm_lb50;
                                                                                    }
                                                                                }
                                                                                void * t402 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                                                uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                                                gm_b16_8 t404 = gm_l0;
                                                                                uint64_t t405 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                uint64_t t406 = gm_f_line_start_pl10jt5(t404, t405);
                                                                                uint64_t t407 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                uint64_t t408 = (uintptr_t)t406;
                                                                                uint64_t t409 = (uintptr_t)t407;
                                                                                if (t408 > t409 || t409 > (uintptr_t)t403) gm_trap_slice(t408, t409, t403, gm_srceoep1gquqdsq, 413, 53);
                                                                                uint64_t t410 = ((uintptr_t)t407) - (uintptr_t)t406;
                                                                                gm_b16_8 t411;
                                                                                GM_ST(void *, (uint8_t *)&t411, (void *)(((uint8_t *)t402 + (uintptr_t)t406 * 1)));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t411 + 8, (uintptr_t)(t410));
                                                                                uint64_t t412 = gm_f_relative_column_ctuu0pd(t411);
                                                                                gm_l64 = t412;
                                                                                gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                                                gm_b16_8 t414 = GM_LD(gm_b16_8, ((uint8_t *)&t413));
                                                                                gm_b16_8 t415 = gm_f_last_line_hk6q5l4(t414);
                                                                                uint64_t t416 = gm_f_relative_column_ctuu0pd(t415);
                                                                                gm_l65 = t416;
                                                                                uint64_t t417 = gm_l64;
                                                                                uint64_t t418 = gm_l65;
                                                                                uint8_t t419 = (t417 > t418);
                                                                                if (t419) {
                                                                                    uint64_t t420 = gm_l64;
                                                                                    uint64_t t421 = gm_l65;
                                                                                    uint64_t x424 = t420;
                                                                                    uint64_t r422 = (uint64_t)(x424 - t421); bool o423 = r422 > x424;
                                                                                    if (o423) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 415, 53);
                                                                                    uint64_t t425 = r422;
                                                                                    gm_l94 = t425;
                                                                                } else {
                                                                                    gm_l94 = ((uint64_t)1ULL);
                                                                                }
                                                                                uint64_t t426 = gm_l94;
                                                                                gm_l57 = t426;
                                                                                goto gm_lb49;
                                                                            }
gm_lb50:;
                                                                        }
gm_lb49:;
                                                                        uint64_t t427 = GM_LD(uint64_t, (((uint8_t *)&gm_l62) + 8));
                                                                        uint8_t t428 = ((t427 == ((uint64_t)0ULL)));
                                                                        if (t428) {
                                                                            void * t429 = GM_LD(void *, (((uint8_t *)&F.l60) + 16));
                                                                            uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 16) + 8));
                                                                            uint64_t t431 = GM_LD(uint64_t, ((((uint8_t *)&F.l60) + 16) + 8));
                                                                            uint64_t x434 = t431;
                                                                            uint64_t r432 = (uint64_t)(x434 - ((uint64_t)1ULL)); bool o433 = r432 > x434;
                                                                            if (o433) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 418, 70);
                                                                            uint64_t t435 = r432;
                                                                            if ((uintptr_t)t435 >= (uintptr_t)(t430)) gm_trap_index((uintptr_t)t435, t430, gm_srceoep1gquqdsq, 418, 59);
                                                                            uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)t429) + (uintptr_t)t435 * 1));
                                                                            uint8_t t437 = gm_f_is_word_kb7cdmu(t436);
                                                                            gm_l96 = t437;
                                                                        } else {
                                                                            gm_l96 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t438 = gm_l96;
                                                                        if (t438) {
                                                                            void * t439 = GM_LD(void *, (((uint8_t *)&F.l56) + 16));
                                                                            uint64_t t440 = GM_LD(uint64_t, ((((uint8_t *)&F.l56) + 16) + 8));
                                                                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t440)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t440, gm_srceoep1gquqdsq, 418, 103);
                                                                            uint8_t t441 = GM_LD(uint8_t, (((uint8_t *)t439) + (uintptr_t)((uint64_t)0ULL) * 1));
                                                                            uint8_t t442 = gm_f_is_word_kb7cdmu(t441);
                                                                            gm_l95 = t442;
                                                                        } else {
                                                                            gm_l95 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t443 = gm_l95;
                                                                        gm_l66 = t443;
                                                                        uint8_t t444 = gm_l66;
                                                                        uint8_t t445 = (uint8_t)!t444;
                                                                        if (t445) {
                                                                            uint8_t t446 = gm_l61;
                                                                            uint8_t t447 = (uint8_t)!t446;
                                                                            if (t447) {
                                                                                gm_l99 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t448 = GM_LD(gm_b16_8, (((uint8_t *)&F.l60) + 16));
                                                                                gm_b16_8 t449 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                                void * t450 = (void *)((uint8_t *)&F.l11);
                                                                                uint8_t t451 = gm_f_would_merge_44g1m96_sso7d0d((void *)NULL, cx, NULL, t448, t449, t450);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ld62_4;
                                                                                }
                                                                                gm_l99 = t451;
                                                                            }
                                                                            uint8_t t452 = gm_l99;
                                                                            if (t452) {
                                                                                gm_l98 = ((uint8_t)1);
                                                                            } else {
                                                                                gm_b16_8 t453 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                                                                                gm_b16_8 t454 = GM_LD(gm_b16_8, ((uint8_t *)&t453));
                                                                                gm_b16_8 t455 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                                uint8_t t456 = gm_f_merges_with_tail_ijmh3nm_sso7d0d((void *)NULL, cx, NULL, t454, t455);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ld62_4;
                                                                                }
                                                                                gm_l98 = t456;
                                                                            }
                                                                            uint8_t t457 = gm_l98;
                                                                            gm_l97 = t457;
                                                                        } else {
                                                                            gm_l97 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t458 = gm_l97;
                                                                        gm_l58 = t458;
                                                                        goto gm_lb46;
                                                                    }
gm_lb48:;
                                                                    {
                                                                        uint8_t t459 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t460 = (uint8_t)(t459 == ((uint8_t)2ULL));
                                                                        if (!t460) {
                                                                            goto gm_lb51;
                                                                        }
                                                                        uint8_t t461 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 32));
                                                                        uint8_t t462 = (uint8_t)!t461;
                                                                        gm_l58 = t462;
                                                                        goto gm_lb46;
                                                                    }
gm_lb51:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 400, 17);
                                                                }
gm_lb46:;
                                                            }
                                                            {
                                                                uint8_t t463 = gm_l58;
                                                                if (t463) {
                                                                    void * t464 = (void *)((uint8_t *)&F.l12);
                                                                    uint64_t t465 = gm_l57;
                                                                    gm_b0_1 t466 = gm_f_push_spaces_732bua4_sso7d0d((void *)NULL, cx, NULL, t464, t465);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t467 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
                                                                        uint8_t t468 = (uint8_t)(t467 == ((uint8_t)1ULL));
                                                                        if (!t468) {
                                                                            goto gm_lb53;
                                                                        }
                                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                                                        gm_l67 = t469;
                                                                        uint64_t t470 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                        uint8_t t471 = (t470 > ((uint64_t)0ULL));
                                                                        if (t471) {
                                                                            void * t472 = GM_LD(void *, ((uint8_t *)&F.l16));
                                                                            uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                            uint64_t t474 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
                                                                            uint64_t x477 = t474;
                                                                            uint64_t r475 = (uint64_t)(x477 - ((uint64_t)1ULL)); bool o476 = r475 > x477;
                                                                            if (o476) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 426, 37);
                                                                            uint64_t t478 = r475;
                                                                            if ((uintptr_t)t478 >= (uintptr_t)(t473)) gm_trap_index((uintptr_t)t478, t473, gm_srceoep1gquqdsq, 426, 31);
                                                                            void * t479 = (void *)(((uint8_t *)t472) + (uintptr_t)t478 * 48);
                                                                            gm_l68 = t479;
                                                                            {
                                                                                {
                                                                                    void * t480 = gm_l68;
                                                                                    uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)t480) + 9));
                                                                                    if (!t481) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t482 = gm_l68;
                                                                                    {
                                                                                        {
                                                                                            uint8_t t483 = (uint8_t)(((((uint8_t *)t482) + 16))[16] != 0);
                                                                                            if (t483) {
                                                                                                goto gm_lb57;
                                                                                            }
                                                                                            gm_l100 = ((uint8_t)1);
                                                                                            goto gm_lb56;
                                                                                        }
gm_lb57:;
                                                                                        {
                                                                                            gm_l100 = ((uint8_t)0);
                                                                                            goto gm_lb56;
                                                                                        }
gm_lb58:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 427, 40);
                                                                                    }
gm_lb56:;
                                                                                    uint8_t t484 = gm_l100;
                                                                                    if (!t484) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t485 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                    uint64_t t486 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                    uint64_t t487 = gm_l67;
                                                                                    if ((uintptr_t)t487 >= (uintptr_t)(t486)) gm_trap_index((uintptr_t)t487, t486, gm_srceoep1gquqdsq, 427, 61);
                                                                                    uint8_t t488 = GM_LD(uint8_t, ((((uint8_t *)t485) + (uintptr_t)t487 * 40) + 34));
                                                                                    if (!t488) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    uint8_t t489 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 35));
                                                                                    uint8_t t490 = (uint8_t)!t489;
                                                                                    if (!t490) {
                                                                                        goto gm_lb55;
                                                                                    }
                                                                                    void * t491 = gm_l68;
                                                                                    gm_b16_8 t492 = gm_l0;
                                                                                    uint64_t t493 = GM_LD(uint64_t, ((uint8_t *)&F.l56));
                                                                                    uint64_t t494 = gm_f_column_r91o38o(t492, t493);
                                                                                    void * t495 = (void *)((uint8_t *)&F.l12);
                                                                                    uint64_t t496 = gm_f_out_column_hr4hgng(t495);
                                                                                    gm_t2lqu8jsj511d t497;
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t497 + 0), t494);
                                                                                    GM_ST(uint64_t, ((uint8_t *)&t497 + 8), t496);
                                                                                    gm_tc70a9dbbmgkg t498;
                                                                                    GM_ST(uint8_t, (uint8_t *)&t498 + 17, 0);
                                                                                    GM_ST(uint16_t, (uint8_t *)&t498 + 18, 0);
                                                                                    GM_ST(uint32_t, (uint8_t *)&t498 + 20, 0);
                                                                                    GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t498), t497);
                                                                                    ((uint8_t *)&t498)[16] = 1;
                                                                                    GM_ST(gm_tc70a9dbbmgkg, (((uint8_t *)t491) + 16), t498);
                                                                                    goto gm_lb54;
                                                                                }
gm_lb55:;
                                                                            }
gm_lb54:;
                                                                        }
                                                                        goto gm_lb52;
                                                                    }
gm_lb53:;
                                                                }
gm_lb52:;
                                                                gm_b16_8 t499 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                uint8_t t500 = gm_f_is_line_string_4eahh26(t499);
                                                                if (t500) {
                                                                    void * t501 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b16_8 t502 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b0_1 t503 = gm_f_write_line_string_52gkeoc_sso7d0d((void *)NULL, cx, NULL, t501, t502);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                    gm_l14 = ((uint64_t)1ULL);
                                                                } else {
                                                                    void * t504 = (void *)((uint8_t *)&F.l12);
                                                                    gm_b16_8 t505 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b0_1 t506 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t504, t505);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ld62_4;
                                                                    }
                                                                }
                                                            }
                                                            {
                                                                uint8_t t507 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 34));
                                                                if (t507) {
                                                                    gm_b16_8 t508 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                    gm_b16_8 t509;
                                                                    GM_ST(void *, (uint8_t *)&t509, (void *)(gm_sh40na9qbga3l));
                                                                    GM_ST(uintptr_t, (uint8_t *)&t509 + 8, (uintptr_t)(1));
                                                                    uint8_t t510 = (gm_eq0iqiubfm7e(((uint8_t *)&t508), ((uint8_t *)&t509)));
                                                                    gm_l69 = t510;
                                                                    gm_l70 = ((uint8_t)0);
                                                                    uint8_t t511 = gm_l69;
                                                                    if (t511) {
                                                                        {
                                                                            {
                                                                                uint8_t t512 = (uint8_t)((((uint8_t *)&gm_l22))[8] != 0);
                                                                                if (!t512) {
                                                                                    goto gm_lb60;
                                                                                }
                                                                                uint64_t t513 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                                                                gm_l71 = t513;
                                                                                void * t514 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                                uint64_t t515 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                                uint64_t t516 = gm_l71;
                                                                                if ((uintptr_t)t516 >= (uintptr_t)(t515)) gm_trap_index((uintptr_t)t516, t515, gm_srceoep1gquqdsq, 443, 53);
                                                                                gm_b16_8 t517 = GM_LD(gm_b16_8, ((((uint8_t *)t514) + (uintptr_t)t516 * 40) + 16));
                                                                                gm_b16_8 t518;
                                                                                GM_ST(void *, (uint8_t *)&t518, (void *)(gm_sl9nvct67or45));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t518 + 8, (uintptr_t)(2));
                                                                                gm_b16_8 t519;
                                                                                GM_ST(void *, (uint8_t *)&t519, (void *)(gm_slpo22sjs83b1));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t519 + 8, (uintptr_t)(4));
                                                                                gm_b16_8 t520;
                                                                                GM_ST(void *, (uint8_t *)&t520, (void *)(gm_s9es2tos1bhfp));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t520 + 8, (uintptr_t)(4));
                                                                                gm_tfeab279c16rr t521;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 0), t518);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 16), t519);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t521 + 32), t520);
                                                                                uint8_t t522 = 0;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 0, ((uint8_t *)&t517))) t522 = 1;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 16, ((uint8_t *)&t517))) t522 = 1;
                                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t521) + 32, ((uint8_t *)&t517))) t522 = 1;
                                                                                uint8_t t523 = (uint8_t)(t522);
                                                                                gm_l70 = t523;
                                                                                goto gm_lb59;
                                                                            }
gm_lb60:;
                                                                        }
gm_lb59:;
                                                                    }
                                                                    {
                                                                        void * t524 = (void *)((uint8_t *)&F.l16);
                                                                        uint64_t t525 = gm_l17;
                                                                        uint8_t t526 = gm_l69;
                                                                        if (t526) {
                                                                            uint8_t t527 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 36));
                                                                            uint8_t t528 = (uint8_t)!t527;
                                                                            gm_l101 = t528;
                                                                        } else {
                                                                            gm_l101 = ((uint8_t)0);
                                                                        }
                                                                        uint8_t t529 = gm_l101;
                                                                        uint8_t t530 = gm_l69;
                                                                        uint8_t t531 = (uint8_t)!t530;
                                                                        gm_tc70a9dbbmgkg t532;
                                                                        memset(&t532, 0, sizeof t532);
                                                                        uint8_t t533 = gm_l70;
                                                                        gm_tsnno3vacsa4v t534;
                                                                        GM_ST(uint16_t, (uint8_t *)&t534 + 10, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t534 + 12, 0);
                                                                        GM_ST(uint8_t, (uint8_t *)&t534 + 41, 0);
                                                                        GM_ST(uint16_t, (uint8_t *)&t534 + 42, 0);
                                                                        GM_ST(uint32_t, (uint8_t *)&t534 + 44, 0);
                                                                        GM_ST(uint64_t, ((uint8_t *)&t534 + 0), t525);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 8), t529);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 9), t531);
                                                                        GM_ST(gm_tc70a9dbbmgkg, ((uint8_t *)&t534 + 16), t532);
                                                                        GM_ST(uint8_t, ((uint8_t *)&t534 + 40), t533);
                                                                        gm_b0_1 t535 = gm_f_push_8h1r7s6_3_sso7d0d((void *)NULL, cx, NULL, t524, &t534);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ld62_4;
                                                                        }
                                                                    }
                                                                }
                                                                uint8_t t536 = gm_f_continues_line_2cliit4(&(*(gm_t88jm1dgsmkjs *)((uint8_t *)&F.l56)));
                                                                gm_l19 = t536;
                                                                gm_b16_8 t537 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                gm_b16_8 t538;
                                                                GM_ST(void *, (uint8_t *)&t538, (void *)(gm_sc8o4oaph9gbr));
                                                                GM_ST(uintptr_t, (uint8_t *)&t538 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t539;
                                                                GM_ST(void *, (uint8_t *)&t539, (void *)(gm_spod3tmkh25up));
                                                                GM_ST(uintptr_t, (uint8_t *)&t539 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t540;
                                                                GM_ST(void *, (uint8_t *)&t540, (void *)(gm_sh40na9qbga3l));
                                                                GM_ST(uintptr_t, (uint8_t *)&t540 + 8, (uintptr_t)(1));
                                                                gm_b16_8 t541;
                                                                GM_ST(void *, (uint8_t *)&t541, (void *)(gm_s2cuflhqkkuaq));
                                                                GM_ST(uintptr_t, (uint8_t *)&t541 + 8, (uintptr_t)(1));
                                                                gm_t0uuhaljsf410 t542;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 0), t538);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 16), t539);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 32), t540);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t542 + 48), t541);
                                                                uint8_t t543 = 0;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 0, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 16, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 32, ((uint8_t *)&t537))) t543 = 1;
                                                                if (gm_eq0iqiubfm7e(((uint8_t *)&t542) + 48, ((uint8_t *)&t537))) t543 = 1;
                                                                uint8_t t544 = (uint8_t)(t543);
                                                                gm_l20 = t544;
                                                                uint8_t t545 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 35));
                                                                uint8_t t546 = (uint8_t)!t545;
                                                                if (t546) {
                                                                    gm_l23 = ((uint8_t)0);
                                                                }
                                                                gm_b16_8 t547 = GM_LD(gm_b16_8, (((uint8_t *)&F.l56) + 16));
                                                                gm_b16_8 t548;
                                                                GM_ST(void *, (uint8_t *)&t548, (void *)(gm_sh40na9qbga3l));
                                                                GM_ST(uintptr_t, (uint8_t *)&t548 + 8, (uintptr_t)(1));
                                                                uint8_t t549 = (gm_eq0iqiubfm7e(((uint8_t *)&t547), ((uint8_t *)&t548)));
                                                                if (t549) {
                                                                    uint8_t t550 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 33));
                                                                    uint8_t t551 = (uint8_t)!t550;
                                                                    gm_l102 = t551;
                                                                } else {
                                                                    gm_l102 = ((uint8_t)0);
                                                                }
                                                            }
                                                            {
                                                                uint8_t t552 = gm_l102;
                                                                gm_l50 = t552;
                                                                uint64_t t553 = gm_l55;
                                                                gm_t8c5h7u09n10a t554;
                                                                GM_ST(uint8_t, (uint8_t *)&t554 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t554 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t554 + 4, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t554 + 0), ((uint8_t)1ULL));
                                                                GM_ST(uint64_t, ((uint8_t *)&t554 + 8), t553);
                                                                gm_l15 = t554;
                                                                goto gm_lb34;
                                                            }
                                                        }
gm_lb45:;
                                                    }
                                                    {
                                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 369, 9);
                                                    }
                                                }
gm_lb34:;
                                            }
                                            {
                                                uint8_t t555 = gm_l50;
                                                if (t555) {
                                                    gm_l103 = ((uint8_t)1);
                                                } else {
                                                    uint8_t t556 = gm_l31;
                                                    if (t556) {
                                                        uint8_t t557 = gm_l21;
                                                        gm_l104 = t557;
                                                    } else {
                                                        gm_l104 = ((uint8_t)0);
                                                    }
                                                    uint8_t t558 = gm_l104;
                                                    gm_l103 = t558;
                                                }
                                                uint8_t t559 = gm_l103;
                                                gm_l21 = t559;
                                                goto gm_lb10;
                                            }
                                        }
gm_lb11:;
                                    }
                                    {
                                        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 292, 5);
                                    }
                                }
gm_lb10:;
                            }
gm_lb9:;
                        }
                        {
                            uint64_t t560 = gm_l25;
                            uint64_t t561 = (uint64_t)((uint64_t)t560 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t561;
                        }
                    }
                }
gm_lb7:;
            }
            {
                uint8_t t562 = gm_l13;
                if (t562) {
                    void * t563 = (void *)((uint8_t *)&F.l12);
                    gm_b0_1 t564 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t563, ((uint8_t)10ULL));
                    if (gm_unw.kind) {
                        goto gm_ld62_4;
                    }
                }
                memmove(((uint8_t *)&gm_l72), ((uint8_t *)&F.l12), 40);
            }
        }
        {
            void * t566 = (void *)((uint8_t *)&F.l16);
            gm_f_deinit_ectdopm_2(t566);
        }
        {
            void * t568 = (void *)((uint8_t *)&F.l11);
            gm_f_deinit_p1kmdo2(t568);
        }
        {
            void * t570 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_aii0n0l(t570);
        }
        {
            void * t572 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_26uqnl1(t572);
        }
        goto gm_ls573;
gm_ld62_4:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t575 = (void *)((uint8_t *)&F.l16);
            gm_f_deinit_ectdopm_2(t575);
            gm_unw = gm_saved;
        }
gm_ld62_3:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t577 = (void *)((uint8_t *)&F.l11);
            gm_f_deinit_p1kmdo2(t577);
            gm_unw = gm_saved;
        }
gm_ld62_2:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t579 = (void *)((uint8_t *)&F.l5);
            gm_f_deinit_aii0n0l(t579);
            gm_unw = gm_saved;
        }
gm_ld62_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t581 = (void *)((uint8_t *)&F.l2);
            gm_f_deinit_26uqnl1(t581);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls573:;
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l72), 40);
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
__attribute__((aligned(4))) uint8_t gm_f_lexes_apart_9scqa7n(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_lexes_apart_9scqa7n F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l6; /* first */
    gm_b16_8 gm_l7; /* second */
    uint64_t gm_l8; /* count */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l12; /* piece */
    GM_STACK_CHECK(&F, 837u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    {
        gm_tjt4ka19str13 t10;
        gm_f_new_jr5ejs0((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t10;
        {
            void * t11 = (void *)((uint8_t *)&F.l2);
            gm_t3mf58gv9kf3n t12 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t11));
            gm_t3mf58gv9kf3n t13 = t12;
            gm_node wn14 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t13, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            {
                gm_trqfvmjtt4sij t17;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t17, (void *)NULL, (&wn14), NULL);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
                F.l3 = t17;
            }
            void * t18 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t19 = gm_l0;
            gm_b0_1 t20 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, (&wn14), NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_ll16;
            }
            void * t21 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t22 = gm_l1;
            gm_b0_1 t23 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, (&wn14), NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_ll16;
            }
            {
                gm_t2792tsg5eg72 t24;
                gm_f_diagnostics_n3kkhf4_sso7d0d((void *)&t24, (void *)NULL, (&wn14), NULL);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
                F.l4 = t24;
            }
            {
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                void * t27 = (void *)((uint8_t *)&F.l4);
                gm_f_lex_dc8mbmf_sso7d0d((void *)&F.l5, (void *)NULL, (&wn14), NULL, ((uint32_t)0ULL), t26, t27);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
            }
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(0));
            gm_l6 = t28;
            gm_b16_8 t29;
            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(0));
            gm_l7 = t29;
            gm_l8 = ((uint64_t)0ULL);
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_l9 = t30;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t31 = gm_l10;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t33 = (t31 < t32);
                    if (!t33) {
                        goto gm_lb3;
                    }
                    {
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t36 = gm_l10;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l11), (((uint8_t *)t34) + (uintptr_t)t36 * 48), 48);
                                }
                                {
                                    gm_t3fcbuehh3bs2 t37 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                                    uint8_t t39 = (uint8_t)((t38 == ((uint8_t)9ULL)));
                                    gm_t3fcbuehh3bs2 t40;
                                    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)9ULL));
                                    if (t39) {
                                        goto gm_lb5;
                                    }
                                }
                                void * t41 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t43 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 4));
                                uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                uint64_t t45 = (uintptr_t)t43;
                                uint64_t t46 = (uintptr_t)t44;
                                if (t45 > t46 || t46 > (uintptr_t)t42) gm_trap_slice(t45, t46, t42, gm_srceoep1gquqdsq, 108, 22);
                                uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)t43;
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t41 + (uintptr_t)t43 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                                gm_l12 = t48;
                                uint64_t t49 = gm_l8;
                                uint8_t t50 = ((t49 == ((uint64_t)0ULL)));
                                if (t50) {
                                    gm_b16_8 t51 = gm_l12;
                                    gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                                    gm_l6 = t52;
                                }
                                uint64_t t53 = gm_l8;
                                uint8_t t54 = ((t53 == ((uint64_t)1ULL)));
                                if (t54) {
                                    gm_b16_8 t55 = gm_l12;
                                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                    gm_l7 = t56;
                                }
                                uint64_t t57 = gm_l8;
                                uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                                if (o59) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 111, 13);
                                uint64_t t60 = r58;
                                gm_l8 = t60;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 106, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t61 = gm_l10;
                    uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t62;
                }
            }
gm_lb3:;
            uint64_t t63 = gm_l8;
            uint8_t t64 = (!(t63 == ((uint64_t)2ULL)));
            if (t64) {
                gm_l17 = ((uint8_t)1);
            } else {
                gm_b16_8 t65 = gm_l6;
                gm_b16_8 t66 = gm_l0;
                uint8_t t67 = (!gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                gm_l17 = t67;
            }
            uint8_t t68 = gm_l17;
            if (t68) {
                gm_l16 = ((uint8_t)1);
            } else {
                gm_b16_8 t69 = gm_l7;
                gm_b16_8 t70 = gm_l1;
                uint8_t t71 = (!gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t70)));
                gm_l16 = t71;
            }
            uint8_t t72 = gm_l16;
            if (t72) {
                gm_l15 = ((uint8_t)1);
            } else {
                void * t73 = (void *)((uint8_t *)&F.l4);
                uint8_t t74 = gm_f_has_errors_if7ai0m(t73);
                gm_l15 = t74;
            }
            uint8_t t75 = gm_l15;
            F.ret = t75;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ll16;
        }
        goto gm_ls76;
gm_ll16:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we15; }
        goto gm_ld9_1;
gm_ls76:;
gm_lb2:;
        F.w0 = gm_l14;
we15:;
        gm_l14 = F.w0;
        uint8_t t77 = gm_l14;
        gm_l13 = t77;
    }
    {
        void * t79 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t79);
    }
    goto gm_ls80;
gm_ld9_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t82 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t82);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls80:;
gm_lb1:;
    uint8_t t83 = gm_l13;
    F.ret = t83;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_lexes_apart_9scqa7n_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_lexes_apart_9scqa7n F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l6; /* first */
    gm_b16_8 gm_l7; /* second */
    uint64_t gm_l8; /* count */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l12; /* piece */
    GM_STACK_CHECK(&F, 837u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    {
        gm_tjt4ka19str13 t10;
        gm_f_new_jr5ejs0_s8bq5vr((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t10;
        {
            void * t11 = (void *)((uint8_t *)&F.l2);
            gm_t3mf58gv9kf3n t12 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t11));
            gm_t3mf58gv9kf3n t13 = t12;
            gm_node wn14 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_s8bq5vr, .env = (void *)&t13, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            {
                gm_trqfvmjtt4sij t17;
                gm_f_list_uvfu1k1_s3ehn79((void *)&t17, (void *)NULL, (&wn14), NULL);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
                F.l3 = t17;
            }
            void * t18 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t19 = gm_l0;
            gm_b0_1 t20 = gm_f_extend_0cs85gs_s3ehn79((void *)NULL, (&wn14), NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_ll16;
            }
            void * t21 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t22 = gm_l1;
            gm_b0_1 t23 = gm_f_extend_0cs85gs_s3ehn79((void *)NULL, (&wn14), NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_ll16;
            }
            {
                gm_t2792tsg5eg72 t24;
                gm_f_diagnostics_n3kkhf4_s3ehn79((void *)&t24, (void *)NULL, (&wn14), NULL);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
                F.l4 = t24;
            }
            {
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                void * t27 = (void *)((uint8_t *)&F.l4);
                gm_f_lex_dc8mbmf_s3ehn79((void *)&F.l5, (void *)NULL, (&wn14), NULL, ((uint32_t)0ULL), t26, t27);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
            }
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(0));
            gm_l6 = t28;
            gm_b16_8 t29;
            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(0));
            gm_l7 = t29;
            gm_l8 = ((uint64_t)0ULL);
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_l9 = t30;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t31 = gm_l10;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t33 = (t31 < t32);
                    if (!t33) {
                        goto gm_lb3;
                    }
                    {
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t36 = gm_l10;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l11), (((uint8_t *)t34) + (uintptr_t)t36 * 48), 48);
                                }
                                {
                                    gm_t3fcbuehh3bs2 t37 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                                    uint8_t t39 = (uint8_t)((t38 == ((uint8_t)9ULL)));
                                    gm_t3fcbuehh3bs2 t40;
                                    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)9ULL));
                                    if (t39) {
                                        goto gm_lb5;
                                    }
                                }
                                void * t41 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t43 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 4));
                                uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                uint64_t t45 = (uintptr_t)t43;
                                uint64_t t46 = (uintptr_t)t44;
                                if (t45 > t46 || t46 > (uintptr_t)t42) gm_trap_slice(t45, t46, t42, gm_srceoep1gquqdsq, 108, 22);
                                uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)t43;
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t41 + (uintptr_t)t43 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                                gm_l12 = t48;
                                uint64_t t49 = gm_l8;
                                uint8_t t50 = ((t49 == ((uint64_t)0ULL)));
                                if (t50) {
                                    gm_b16_8 t51 = gm_l12;
                                    gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                                    gm_l6 = t52;
                                }
                                uint64_t t53 = gm_l8;
                                uint8_t t54 = ((t53 == ((uint64_t)1ULL)));
                                if (t54) {
                                    gm_b16_8 t55 = gm_l12;
                                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                    gm_l7 = t56;
                                }
                                uint64_t t57 = gm_l8;
                                uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                                if (o59) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 111, 13);
                                uint64_t t60 = r58;
                                gm_l8 = t60;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 106, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t61 = gm_l10;
                    uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t62;
                }
            }
gm_lb3:;
            uint64_t t63 = gm_l8;
            uint8_t t64 = (!(t63 == ((uint64_t)2ULL)));
            if (t64) {
                gm_l17 = ((uint8_t)1);
            } else {
                gm_b16_8 t65 = gm_l6;
                gm_b16_8 t66 = gm_l0;
                uint8_t t67 = (!gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                gm_l17 = t67;
            }
            uint8_t t68 = gm_l17;
            if (t68) {
                gm_l16 = ((uint8_t)1);
            } else {
                gm_b16_8 t69 = gm_l7;
                gm_b16_8 t70 = gm_l1;
                uint8_t t71 = (!gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t70)));
                gm_l16 = t71;
            }
            uint8_t t72 = gm_l16;
            if (t72) {
                gm_l15 = ((uint8_t)1);
            } else {
                void * t73 = (void *)((uint8_t *)&F.l4);
                uint8_t t74 = gm_f_has_errors_if7ai0m(t73);
                gm_l15 = t74;
            }
            uint8_t t75 = gm_l15;
            F.ret = t75;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ll16;
        }
        goto gm_ls76;
gm_ll16:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we15; }
        goto gm_ld9_1;
gm_ls76:;
gm_lb2:;
        F.w0 = gm_l14;
we15:;
        gm_l14 = F.w0;
        uint8_t t77 = gm_l14;
        gm_l13 = t77;
    }
    {
        void * t79 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t79);
    }
    goto gm_ls80;
gm_ld9_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t82 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t82);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls80:;
gm_lb1:;
    uint8_t t83 = gm_l13;
    F.ret = t83;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_lexes_apart_9scqa7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_lexes_apart_9scqa7n F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    gm_b16_8 gm_l6; /* first */
    gm_b16_8 gm_l7; /* second */
    uint64_t gm_l8; /* count */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    gm_b16_8 gm_l12; /* piece */
    GM_STACK_CHECK(&F, 837u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    {
        gm_tjt4ka19str13 t10;
        gm_f_new_jr5ejs0_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t10;
        {
            void * t11 = (void *)((uint8_t *)&F.l2);
            gm_t3mf58gv9kf3n t12 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t11));
            gm_t3mf58gv9kf3n t13 = t12;
            gm_node wn14 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_sso7d0d, .env = (void *)&t13, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            {
                gm_trqfvmjtt4sij t17;
                gm_f_list_uvfu1k1_s8bq5vr((void *)&t17, (void *)NULL, (&wn14), NULL);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
                F.l3 = t17;
            }
            void * t18 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t19 = gm_l0;
            gm_b0_1 t20 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, (&wn14), NULL, t18, t19);
            if (gm_unw.kind) {
                goto gm_ll16;
            }
            void * t21 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t22 = gm_l1;
            gm_b0_1 t23 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, (&wn14), NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_ll16;
            }
            {
                gm_t2792tsg5eg72 t24;
                gm_f_diagnostics_n3kkhf4_s8bq5vr((void *)&t24, (void *)NULL, (&wn14), NULL);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
                F.l4 = t24;
            }
            {
                gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                void * t27 = (void *)((uint8_t *)&F.l4);
                gm_f_lex_dc8mbmf_s8bq5vr((void *)&F.l5, (void *)NULL, (&wn14), NULL, ((uint32_t)0ULL), t26, t27);
                if (gm_unw.kind) {
                    goto gm_ll16;
                }
            }
            gm_b16_8 t28;
            GM_ST(void *, (uint8_t *)&t28, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(0));
            gm_l6 = t28;
            gm_b16_8 t29;
            GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(0));
            gm_l7 = t29;
            gm_l8 = ((uint64_t)0ULL);
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
            gm_l9 = t30;
            gm_l10 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t31 = gm_l10;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                    uint8_t t33 = (t31 < t32);
                    if (!t33) {
                        goto gm_lb3;
                    }
                    {
                        void * t34 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t36 = gm_l10;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l11), (((uint8_t *)t34) + (uintptr_t)t36 * 48), 48);
                                }
                                {
                                    gm_t3fcbuehh3bs2 t37 = GM_LD(gm_t3fcbuehh3bs2, ((uint8_t *)&F.l11));
                                    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&t37) + 0));
                                    uint8_t t39 = (uint8_t)((t38 == ((uint8_t)9ULL)));
                                    gm_t3fcbuehh3bs2 t40;
                                    GM_ST(uint8_t, (uint8_t *)&t40 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t40 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t40 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t40 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t40 + 0), ((uint8_t)9ULL));
                                    if (t39) {
                                        goto gm_lb5;
                                    }
                                }
                                void * t41 = GM_LD(void *, ((uint8_t *)&F.l3));
                                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
                                uint32_t t43 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 4));
                                uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)&F.l11) + 32) + 8));
                                uint64_t t45 = (uintptr_t)t43;
                                uint64_t t46 = (uintptr_t)t44;
                                if (t45 > t46 || t46 > (uintptr_t)t42) gm_trap_slice(t45, t46, t42, gm_srceoep1gquqdsq, 108, 22);
                                uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)t43;
                                gm_b16_8 t48;
                                GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t41 + (uintptr_t)t43 * 1)));
                                GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
                                gm_l12 = t48;
                                uint64_t t49 = gm_l8;
                                uint8_t t50 = ((t49 == ((uint64_t)0ULL)));
                                if (t50) {
                                    gm_b16_8 t51 = gm_l12;
                                    gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                                    gm_l6 = t52;
                                }
                                uint64_t t53 = gm_l8;
                                uint8_t t54 = ((t53 == ((uint64_t)1ULL)));
                                if (t54) {
                                    gm_b16_8 t55 = gm_l12;
                                    gm_b16_8 t56 = GM_LD(gm_b16_8, ((uint8_t *)&t55));
                                    gm_l7 = t56;
                                }
                                uint64_t t57 = gm_l8;
                                uint64_t r58; bool o59 = __builtin_add_overflow(t57, ((uint64_t)1ULL), &r58);
                                if (o59) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 111, 13);
                                uint64_t t60 = r58;
                                gm_l8 = t60;
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 106, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t61 = gm_l10;
                    uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                    gm_l10 = t62;
                }
            }
gm_lb3:;
            uint64_t t63 = gm_l8;
            uint8_t t64 = (!(t63 == ((uint64_t)2ULL)));
            if (t64) {
                gm_l17 = ((uint8_t)1);
            } else {
                gm_b16_8 t65 = gm_l6;
                gm_b16_8 t66 = gm_l0;
                uint8_t t67 = (!gm_eq0iqiubfm7e(((uint8_t *)&t65), ((uint8_t *)&t66)));
                gm_l17 = t67;
            }
            uint8_t t68 = gm_l17;
            if (t68) {
                gm_l16 = ((uint8_t)1);
            } else {
                gm_b16_8 t69 = gm_l7;
                gm_b16_8 t70 = gm_l1;
                uint8_t t71 = (!gm_eq0iqiubfm7e(((uint8_t *)&t69), ((uint8_t *)&t70)));
                gm_l16 = t71;
            }
            uint8_t t72 = gm_l16;
            if (t72) {
                gm_l15 = ((uint8_t)1);
            } else {
                void * t73 = (void *)((uint8_t *)&F.l4);
                uint8_t t74 = gm_f_has_errors_if7ai0m(t73);
                gm_l15 = t74;
            }
            uint8_t t75 = gm_l15;
            F.ret = t75;
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ll16;
        }
        goto gm_ls76;
gm_ll16:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we15; }
        goto gm_ld9_1;
gm_ls76:;
gm_lb2:;
        F.w0 = gm_l14;
we15:;
        gm_l14 = F.w0;
        uint8_t t77 = gm_l14;
        gm_l13 = t77;
    }
    {
        void * t79 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t79);
    }
    goto gm_ls80;
gm_ld9_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t82 = (void *)((uint8_t *)&F.l2);
        gm_f_deinit_sejdpqv(t82);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls80:;
gm_lb1:;
    uint8_t t83 = gm_l13;
    F.ret = t83;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_merges_with_tail_ijmh3nm(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_merges_with_tail_ijmh3nm F;
    gm_b16_8 gm_l0; /* out */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* tail */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 721u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
        if (t16) {
            gm_l12 = ((uint8_t)1);
        } else {
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t18, gm_srceoep1gquqdsq, 120, 40);
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t20 = gm_f_is_punct_char_3bc3hom(t19);
            uint8_t t21 = (uint8_t)!t20;
            gm_l12 = t21;
        }
        uint8_t t22 = gm_l12;
        if (t22) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_l2 = t23;
        {
            for (;;) {
                uint64_t t24 = gm_l2;
                uint8_t t25 = (t24 > ((uint64_t)0ULL));
                if (!t25) {
                    goto gm_lb2;
                }
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t27 = gm_l2;
                uint64_t x30 = t26;
                uint64_t r28 = (uint64_t)(x30 - t27); bool o29 = r28 > x30;
                if (o29) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 25);
                uint64_t t31 = r28;
                uint8_t t32 = (t31 < ((uint64_t)3ULL));
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t35 = gm_l2;
                uint64_t x38 = t35;
                uint64_t r36 = (uint64_t)(x38 - ((uint64_t)1ULL)); bool o37 = r36 > x38;
                if (o37) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 67);
                uint64_t t39 = r36;
                if ((uintptr_t)t39 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t39, t34, gm_srceoep1gquqdsq, 122, 63);
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t39 * 1));
                uint8_t t41 = gm_f_is_punct_char_3bc3hom(t40);
                if (!t41) {
                    goto gm_lb2;
                }
                {
                    uint64_t t42 = gm_l2;
                    uint64_t x45 = t42;
                    uint64_t r43 = (uint64_t)(x45 - ((uint64_t)1ULL)); bool o44 = r43 > x45;
                    if (o44) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 81);
                    uint64_t t46 = r43;
                    gm_l2 = t46;
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t49 = gm_l2;
        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t51 = (uintptr_t)t49;
        uint64_t t52 = (uintptr_t)t50;
        if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srceoep1gquqdsq, 123, 13);
        uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
        gm_l3 = t54;
        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t56 = (t55 < ((uint64_t)2ULL));
        if (t56) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_tjt4ka19str13 t57;
        gm_f_new_jr5ejs0((void *)&t57, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t57;
        {
            void * t58 = (void *)((uint8_t *)&F.l4);
            gm_t3mf58gv9kf3n t59 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t58));
            gm_t3mf58gv9kf3n t60 = t59;
            gm_node wn61 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul, .env = (void *)&t60, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            {
                gm_trqfvmjtt4sij t64;
                gm_f_list_uvfu1k1_sso7d0d((void *)&t64, (void *)NULL, (&wn61), NULL);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
                F.l5 = t64;
            }
            void * t65 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t66 = gm_l3;
            gm_b0_1 t67 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, (&wn61), NULL, t65, t66);
            if (gm_unw.kind) {
                goto gm_ll63;
            }
            void * t68 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t69 = gm_l1;
            gm_b0_1 t70 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, (&wn61), NULL, t68, t69);
            if (gm_unw.kind) {
                goto gm_ll63;
            }
            {
                gm_t2792tsg5eg72 t71;
                gm_f_diagnostics_n3kkhf4_sso7d0d((void *)&t71, (void *)NULL, (&wn61), NULL);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
                F.l6 = t71;
            }
            {
                gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                void * t74 = (void *)((uint8_t *)&F.l6);
                gm_f_lex_dc8mbmf_sso7d0d((void *)&F.l7, (void *)NULL, (&wn61), NULL, ((uint32_t)0ULL), t73, t74);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
            }
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_l8 = t75;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t76 = gm_l9;
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t78 = (t76 < t77);
                    if (!t78) {
                        goto gm_lb6;
                    }
                    {
                        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t81 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t79) + (uintptr_t)t81 * 48), 48);
                                uint32_t t82 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 4));
                                uint64_t t83 = (uint64_t)t82;
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint8_t t85 = ((t83 == t84));
                                if (t85) {
                                    F.ret = ((uint8_t)0);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll63;
                                }
                                {
                                    {
                                        uint32_t t86 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 4));
                                        uint64_t t87 = (uint64_t)t86;
                                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint8_t t89 = (t87 < t88);
                                        if (!t89) {
                                            goto gm_lb12;
                                        }
                                        uint32_t t90 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 8));
                                        uint64_t t91 = (uint64_t)t90;
                                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint8_t t93 = (t91 > t92);
                                        if (!t93) {
                                            goto gm_lb12;
                                        }
                                        F.ret = ((uint8_t)1);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll63;
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 133, 9);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t94 = gm_l9;
                    uint64_t t95 = (uint64_t)((uint64_t)t94 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t95;
                }
            }
gm_lb6:;
            F.ret = ((uint8_t)1);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ll63;
        }
        goto gm_ls96;
gm_ll63:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we62; }
        goto gm_ld14_1;
gm_ls96:;
gm_lb5:;
        F.w1 = gm_l13;
we62:;
        gm_l13 = F.w1;
        uint8_t t97 = gm_l13;
        gm_l11 = t97;
    }
    {
        void * t99 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_sejdpqv(t99);
    }
    goto gm_ls100;
gm_ld14_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t102 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_sejdpqv(t102);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls100:;
gm_lb1:;
    uint8_t t103 = gm_l11;
    F.ret = t103;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_merges_with_tail_ijmh3nm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_merges_with_tail_ijmh3nm F;
    gm_b16_8 gm_l0; /* out */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* tail */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 721u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
        if (t16) {
            gm_l12 = ((uint8_t)1);
        } else {
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t18, gm_srceoep1gquqdsq, 120, 40);
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t20 = gm_f_is_punct_char_3bc3hom(t19);
            uint8_t t21 = (uint8_t)!t20;
            gm_l12 = t21;
        }
        uint8_t t22 = gm_l12;
        if (t22) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_l2 = t23;
        {
            for (;;) {
                uint64_t t24 = gm_l2;
                uint8_t t25 = (t24 > ((uint64_t)0ULL));
                if (!t25) {
                    goto gm_lb2;
                }
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t27 = gm_l2;
                uint64_t x30 = t26;
                uint64_t r28 = (uint64_t)(x30 - t27); bool o29 = r28 > x30;
                if (o29) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 25);
                uint64_t t31 = r28;
                uint8_t t32 = (t31 < ((uint64_t)3ULL));
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t35 = gm_l2;
                uint64_t x38 = t35;
                uint64_t r36 = (uint64_t)(x38 - ((uint64_t)1ULL)); bool o37 = r36 > x38;
                if (o37) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 67);
                uint64_t t39 = r36;
                if ((uintptr_t)t39 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t39, t34, gm_srceoep1gquqdsq, 122, 63);
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t39 * 1));
                uint8_t t41 = gm_f_is_punct_char_3bc3hom(t40);
                if (!t41) {
                    goto gm_lb2;
                }
                {
                    uint64_t t42 = gm_l2;
                    uint64_t x45 = t42;
                    uint64_t r43 = (uint64_t)(x45 - ((uint64_t)1ULL)); bool o44 = r43 > x45;
                    if (o44) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 81);
                    uint64_t t46 = r43;
                    gm_l2 = t46;
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t49 = gm_l2;
        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t51 = (uintptr_t)t49;
        uint64_t t52 = (uintptr_t)t50;
        if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srceoep1gquqdsq, 123, 13);
        uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
        gm_l3 = t54;
        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t56 = (t55 < ((uint64_t)2ULL));
        if (t56) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_tjt4ka19str13 t57;
        gm_f_new_jr5ejs0_s8bq5vr((void *)&t57, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t57;
        {
            void * t58 = (void *)((uint8_t *)&F.l4);
            gm_t3mf58gv9kf3n t59 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t58));
            gm_t3mf58gv9kf3n t60 = t59;
            gm_node wn61 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_s8bq5vr, .env = (void *)&t60, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            {
                gm_trqfvmjtt4sij t64;
                gm_f_list_uvfu1k1_s3ehn79((void *)&t64, (void *)NULL, (&wn61), NULL);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
                F.l5 = t64;
            }
            void * t65 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t66 = gm_l3;
            gm_b0_1 t67 = gm_f_extend_0cs85gs_s3ehn79((void *)NULL, (&wn61), NULL, t65, t66);
            if (gm_unw.kind) {
                goto gm_ll63;
            }
            void * t68 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t69 = gm_l1;
            gm_b0_1 t70 = gm_f_extend_0cs85gs_s3ehn79((void *)NULL, (&wn61), NULL, t68, t69);
            if (gm_unw.kind) {
                goto gm_ll63;
            }
            {
                gm_t2792tsg5eg72 t71;
                gm_f_diagnostics_n3kkhf4_s3ehn79((void *)&t71, (void *)NULL, (&wn61), NULL);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
                F.l6 = t71;
            }
            {
                gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                void * t74 = (void *)((uint8_t *)&F.l6);
                gm_f_lex_dc8mbmf_s3ehn79((void *)&F.l7, (void *)NULL, (&wn61), NULL, ((uint32_t)0ULL), t73, t74);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
            }
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_l8 = t75;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t76 = gm_l9;
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t78 = (t76 < t77);
                    if (!t78) {
                        goto gm_lb6;
                    }
                    {
                        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t81 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t79) + (uintptr_t)t81 * 48), 48);
                                uint32_t t82 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 4));
                                uint64_t t83 = (uint64_t)t82;
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint8_t t85 = ((t83 == t84));
                                if (t85) {
                                    F.ret = ((uint8_t)0);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll63;
                                }
                                {
                                    {
                                        uint32_t t86 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 4));
                                        uint64_t t87 = (uint64_t)t86;
                                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint8_t t89 = (t87 < t88);
                                        if (!t89) {
                                            goto gm_lb12;
                                        }
                                        uint32_t t90 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 8));
                                        uint64_t t91 = (uint64_t)t90;
                                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint8_t t93 = (t91 > t92);
                                        if (!t93) {
                                            goto gm_lb12;
                                        }
                                        F.ret = ((uint8_t)1);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll63;
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 133, 9);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t94 = gm_l9;
                    uint64_t t95 = (uint64_t)((uint64_t)t94 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t95;
                }
            }
gm_lb6:;
            F.ret = ((uint8_t)1);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ll63;
        }
        goto gm_ls96;
gm_ll63:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we62; }
        goto gm_ld14_1;
gm_ls96:;
gm_lb5:;
        F.w1 = gm_l13;
we62:;
        gm_l13 = F.w1;
        uint8_t t97 = gm_l13;
        gm_l11 = t97;
    }
    {
        void * t99 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_sejdpqv(t99);
    }
    goto gm_ls100;
gm_ld14_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t102 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_sejdpqv(t102);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls100:;
gm_lb1:;
    uint8_t t103 = gm_l11;
    F.ret = t103;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_merges_with_tail_ijmh3nm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_merges_with_tail_ijmh3nm F;
    gm_b16_8 gm_l0; /* out */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* tail */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 721u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
        if (t16) {
            gm_l12 = ((uint8_t)1);
        } else {
            void * t17 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t18, gm_srceoep1gquqdsq, 120, 40);
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t20 = gm_f_is_punct_char_3bc3hom(t19);
            uint8_t t21 = (uint8_t)!t20;
            gm_l12 = t21;
        }
        uint8_t t22 = gm_l12;
        if (t22) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        gm_l2 = t23;
        {
            for (;;) {
                uint64_t t24 = gm_l2;
                uint8_t t25 = (t24 > ((uint64_t)0ULL));
                if (!t25) {
                    goto gm_lb2;
                }
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t27 = gm_l2;
                uint64_t x30 = t26;
                uint64_t r28 = (uint64_t)(x30 - t27); bool o29 = r28 > x30;
                if (o29) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 25);
                uint64_t t31 = r28;
                uint8_t t32 = (t31 < ((uint64_t)3ULL));
                if (!t32) {
                    goto gm_lb2;
                }
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t35 = gm_l2;
                uint64_t x38 = t35;
                uint64_t r36 = (uint64_t)(x38 - ((uint64_t)1ULL)); bool o37 = r36 > x38;
                if (o37) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 67);
                uint64_t t39 = r36;
                if ((uintptr_t)t39 >= (uintptr_t)(t34)) gm_trap_index((uintptr_t)t39, t34, gm_srceoep1gquqdsq, 122, 63);
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t39 * 1));
                uint8_t t41 = gm_f_is_punct_char_3bc3hom(t40);
                if (!t41) {
                    goto gm_lb2;
                }
                {
                    uint64_t t42 = gm_l2;
                    uint64_t x45 = t42;
                    uint64_t r43 = (uint64_t)(x45 - ((uint64_t)1ULL)); bool o44 = r43 > x45;
                    if (o44) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 122, 81);
                    uint64_t t46 = r43;
                    gm_l2 = t46;
                }
gm_lb4:;
            }
        }
gm_lb2:;
        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t49 = gm_l2;
        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t51 = (uintptr_t)t49;
        uint64_t t52 = (uintptr_t)t50;
        if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srceoep1gquqdsq, 123, 13);
        uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
        gm_b16_8 t54;
        GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
        GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
        gm_l3 = t54;
        uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t56 = (t55 < ((uint64_t)2ULL));
        if (t56) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        gm_tjt4ka19str13 t57;
        gm_f_new_jr5ejs0_sso7d0d((void *)&t57, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t57;
        {
            void * t58 = (void *)((uint8_t *)&F.l4);
            gm_t3mf58gv9kf3n t59 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_5m783ja(t58));
            gm_t3mf58gv9kf3n t60 = t59;
            gm_node wn61 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3t1u951rul_sso7d0d, .env = (void *)&t60, .hctx = cx, .with_frame = &F.h, .with_label = 1, .result = (void *)&F.w1, .fw = NULL, .next = cx};
            {
                gm_trqfvmjtt4sij t64;
                gm_f_list_uvfu1k1_s8bq5vr((void *)&t64, (void *)NULL, (&wn61), NULL);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
                F.l5 = t64;
            }
            void * t65 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t66 = gm_l3;
            gm_b0_1 t67 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, (&wn61), NULL, t65, t66);
            if (gm_unw.kind) {
                goto gm_ll63;
            }
            void * t68 = (void *)((uint8_t *)&F.l5);
            gm_b16_8 t69 = gm_l1;
            gm_b0_1 t70 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, (&wn61), NULL, t68, t69);
            if (gm_unw.kind) {
                goto gm_ll63;
            }
            {
                gm_t2792tsg5eg72 t71;
                gm_f_diagnostics_n3kkhf4_s8bq5vr((void *)&t71, (void *)NULL, (&wn61), NULL);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
                F.l6 = t71;
            }
            {
                gm_b16_8 t72 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                void * t74 = (void *)((uint8_t *)&F.l6);
                gm_f_lex_dc8mbmf_s8bq5vr((void *)&F.l7, (void *)NULL, (&wn61), NULL, ((uint32_t)0ULL), t73, t74);
                if (gm_unw.kind) {
                    goto gm_ll63;
                }
            }
            gm_b16_8 t75 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
            gm_l8 = t75;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t76 = gm_l9;
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t78 = (t76 < t77);
                    if (!t78) {
                        goto gm_lb6;
                    }
                    {
                        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t81 = gm_l9;
                        {
                            {
                                memmove(((uint8_t *)&F.l10), (((uint8_t *)t79) + (uintptr_t)t81 * 48), 48);
                                uint32_t t82 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 4));
                                uint64_t t83 = (uint64_t)t82;
                                uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint8_t t85 = ((t83 == t84));
                                if (t85) {
                                    F.ret = ((uint8_t)0);
                                    gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                    goto gm_ll63;
                                }
                                {
                                    {
                                        uint32_t t86 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 4));
                                        uint64_t t87 = (uint64_t)t86;
                                        uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint8_t t89 = (t87 < t88);
                                        if (!t89) {
                                            goto gm_lb12;
                                        }
                                        uint32_t t90 = GM_LD(uint32_t, ((((uint8_t *)&F.l10) + 32) + 8));
                                        uint64_t t91 = (uint64_t)t90;
                                        uint64_t t92 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        uint8_t t93 = (t91 > t92);
                                        if (!t93) {
                                            goto gm_lb12;
                                        }
                                        F.ret = ((uint8_t)1);
                                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                        goto gm_ll63;
                                    }
gm_lb12:;
                                }
gm_lb11:;
                                goto gm_lb9;
                            }
gm_lb10:;
                            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 133, 9);
                        }
gm_lb9:;
                    }
gm_lb8:;
                    uint64_t t94 = gm_l9;
                    uint64_t t95 = (uint64_t)((uint64_t)t94 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t95;
                }
            }
gm_lb6:;
            F.ret = ((uint8_t)1);
            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
            goto gm_ll63;
        }
        goto gm_ls96;
gm_ll63:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 1) {
        gm_unw.kind = GM_NONE; goto we62; }
        goto gm_ld14_1;
gm_ls96:;
gm_lb5:;
        F.w1 = gm_l13;
we62:;
        gm_l13 = F.w1;
        uint8_t t97 = gm_l13;
        gm_l11 = t97;
    }
    {
        void * t99 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_sejdpqv(t99);
    }
    goto gm_ls100;
gm_ld14_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t102 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_sejdpqv(t102);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls100:;
gm_lb1:;
    uint8_t t103 = gm_l11;
    F.ret = t103;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_next_tok_qap88op(gm_b16_8 a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_next_tok_qap88op F;
    gm_b16_8 gm_l0; /* items */
    uint64_t gm_l1; /* from */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* k */
    uint64_t gm_l5; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 219u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t9 = gm_l1;
    gm_l3 = t9;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l2 = t10;
    {
        for (;;) {
            uint64_t t11 = gm_l3;
            uint64_t t12 = gm_l2;
            uint8_t t13 = (t11 < t12);
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l3;
                        gm_l4 = t14;
                        {
                            {
                                void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t17 = gm_l4;
                                uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t15) + (uintptr_t)t17 * 40) + 0));
                                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)0ULL));
                                if (!t19) {
                                    goto gm_lb7;
                                }
                                uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t15) + (uintptr_t)t17 * 40) + 8));
                                gm_l5 = t20;
                                uint64_t t21 = gm_l5;
                                gm_tf5srh4mp4b3i t22;
                                GM_ST(uint8_t, (uint8_t *)&t22 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t22 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t22 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t22), t21);
                                ((uint8_t *)&t22)[8] = 1;
                                F.ret = t22;
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 241, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l3;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t24;
        }
    }
gm_lb1:;
    gm_tf5srh4mp4b3i t25;
    memset(&t25, 0, sizeof t25);
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint64_t gm_f_relative_column_ctuu0pd(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_scan_gap_tkq0f9l(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_scan_gap_tkq0f9l F;
    gm_b16_8 gm_l0; /* gap */
    void * gm_l1; /* items */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* ws_start */
    uint8_t gm_l4; /* b */
    uint64_t gm_l5; /* end */
    int32_t gm_l6; /* depth */
    uint64_t gm_l7; /* j */
    GM_STACK_CHECK(&F, 1029u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l8;
    gm_tqs5p4n2tq19v gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l2;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t21 = gm_l2;
                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)t21 * 1));
                gm_l4 = t22;
                uint8_t t23 = gm_l4;
                uint8_t t24 = ((t23 == ((uint8_t)10ULL)));
                if (t24) {
                    void * t25 = gm_l1;
                    gm_tj63kbqqj2092 t26;
                    memset(&t26, 0, sizeof t26);
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                    gm_b0_1 t27 = gm_f_push_1e500nc_4((void *)NULL, cx, NULL, t25, &t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t28 = gm_l2;
                    uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
                    if (o30) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 35, 13);
                    uint64_t t31 = r29;
                    gm_l2 = t31;
                    uint64_t t32 = gm_l2;
                    gm_l3 = t32;
                } else {
                    uint8_t t33 = gm_l4;
                    uint8_t t34 = ((t33 == ((uint8_t)59ULL)));
                    if (t34) {
                        void * t35 = gm_l1;
                        gm_tj63kbqqj2092 t36;
                        memset(&t36, 0, sizeof t36);
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
                        gm_b0_1 t37 = gm_f_push_1e500nc_4((void *)NULL, cx, NULL, t35, &t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t38 = gm_l2;
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 39, 13);
                        uint64_t t41 = r39;
                        gm_l2 = t41;
                        uint64_t t42 = gm_l2;
                        gm_l3 = t42;
                    } else {
                        {
                            {
                                uint8_t t43 = gm_l4;
                                uint8_t t44 = ((t43 == ((uint8_t)47ULL)));
                                if (!t44) {
                                    goto gm_lb5;
                                }
                                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t47 = gm_l2;
                                uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)1ULL), &r48);
                                if (o49) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 41, 40);
                                uint64_t t50 = r48;
                                uint8_t t51 = (t50 < t46);
                                if (t51) {
                                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)t50 * 1));
                                    gm_tqs5p4n2tq19v t53;
                                    GM_ST(uint8_t, ((uint8_t *)&t53), t52);
                                    ((uint8_t *)&t53)[1] = 1;
                                    gm_l8 = t53;
                                } else {
                                    gm_tqs5p4n2tq19v t54;
                                    memset(&t54, 0, sizeof t54);
                                    gm_l8 = t54;
                                }
                                gm_tqs5p4n2tq19v t55 = gm_l8;
                                gm_tqs5p4n2tq19v t56;
                                GM_ST(uint8_t, ((uint8_t *)&t56), ((uint8_t)47ULL));
                                ((uint8_t *)&t56)[1] = 1;
                                uint8_t t57 = (gm_eqb44cb3cf1n(((uint8_t *)&t55), ((uint8_t *)&t56)));
                                if (!t57) {
                                    goto gm_lb5;
                                }
                                gm_b16_8 t58 = gm_l0;
                                uint64_t t59 = gm_l2;
                                uint64_t t60 = gm_f_line_end_jm825k5(t58, t59);
                                gm_l5 = t60;
                                {
                                    void * t61 = gm_l1;
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t64 = gm_l2;
                                    uint64_t t65 = gm_l5;
                                    uint64_t t66 = (uintptr_t)t64;
                                    uint64_t t67 = (uintptr_t)t65;
                                    if (t66 > t67 || t67 > (uintptr_t)t63) gm_trap_slice(t66, t67, t63, gm_srceoep1gquqdsq, 43, 54);
                                    uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)t64;
                                    gm_b16_8 t69;
                                    GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t62 + (uintptr_t)t64 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
                                    gm_b16_8 t70 = gm_f_trim_end_d3d35bq(t69);
                                    void * t71 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t73 = gm_l3;
                                    uint64_t t74 = gm_l2;
                                    uint64_t t75 = (uintptr_t)t73;
                                    uint64_t t76 = (uintptr_t)t74;
                                    if (t75 > t76 || t76 > (uintptr_t)t72) gm_trap_slice(t75, t76, t72, gm_srceoep1gquqdsq, 43, 72);
                                    uint64_t t77 = ((uintptr_t)t74) - (uintptr_t)t73;
                                    gm_b16_8 t78;
                                    GM_ST(void *, (uint8_t *)&t78, (void *)(((uint8_t *)t71 + (uintptr_t)t73 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(t77));
                                    gm_t6j6smj7qoctu t79;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t70);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t79 + 16), t78);
                                    gm_tj63kbqqj2092 t80;
                                    GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t80 + 8), t79);
                                    gm_b0_1 t81 = gm_f_push_1e500nc_4((void *)NULL, cx, NULL, t61, &t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t82 = gm_l5;
                                gm_l2 = t82;
                                uint64_t t83 = gm_l2;
                                gm_l3 = t83;
                                goto gm_lb4;
                            }
gm_lb5:;
                            {
                                {
                                    uint8_t t84 = gm_l4;
                                    uint8_t t85 = ((t84 == ((uint8_t)47ULL)));
                                    if (!t85) {
                                        goto gm_lb7;
                                    }
                                    void * t86 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t88 = gm_l2;
                                    uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                                    if (o90) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 46, 40);
                                    uint64_t t91 = r89;
                                    uint8_t t92 = (t91 < t87);
                                    if (t92) {
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t91 * 1));
                                        gm_tqs5p4n2tq19v t94;
                                        GM_ST(uint8_t, ((uint8_t *)&t94), t93);
                                        ((uint8_t *)&t94)[1] = 1;
                                        gm_l9 = t94;
                                    } else {
                                        gm_tqs5p4n2tq19v t95;
                                        memset(&t95, 0, sizeof t95);
                                        gm_l9 = t95;
                                    }
                                    gm_tqs5p4n2tq19v t96 = gm_l9;
                                    gm_tqs5p4n2tq19v t97;
                                    GM_ST(uint8_t, ((uint8_t *)&t97), ((uint8_t)42ULL));
                                    ((uint8_t *)&t97)[1] = 1;
                                    uint8_t t98 = (gm_eqb44cb3cf1n(((uint8_t *)&t96), ((uint8_t *)&t97)));
                                    if (!t98) {
                                        goto gm_lb7;
                                    }
                                    gm_l6 = ((int32_t)1LL);
                                    uint64_t t99 = gm_l2;
                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)2ULL), &r100);
                                    if (o101) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 48, 18);
                                    uint64_t t102 = r100;
                                    gm_l7 = t102;
                                    {
                                        for (;;) {
                                            int32_t t103 = gm_l6;
                                            uint8_t t104 = (t103 > ((int32_t)0LL));
                                            if (!t104) {
                                                goto gm_lb8;
                                            }
                                            uint64_t t105 = gm_l7;
                                            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t107 = (t105 < t106);
                                            if (!t107) {
                                                goto gm_lb8;
                                            }
                                            {
                                                {
                                                    {
                                                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t110 = gm_l7;
                                                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1));
                                                        uint8_t t112 = ((t111 == ((uint8_t)47ULL)));
                                                        if (!t112) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t113 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t115 = gm_l7;
                                                        uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)1ULL), &r116);
                                                        if (o117) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 50, 46);
                                                        uint64_t t118 = r116;
                                                        uint8_t t119 = (t118 < t114);
                                                        if (t119) {
                                                            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t113) + (uintptr_t)t118 * 1));
                                                            gm_tqs5p4n2tq19v t121;
                                                            GM_ST(uint8_t, ((uint8_t *)&t121), t120);
                                                            ((uint8_t *)&t121)[1] = 1;
                                                            gm_l10 = t121;
                                                        } else {
                                                            gm_tqs5p4n2tq19v t122;
                                                            memset(&t122, 0, sizeof t122);
                                                            gm_l10 = t122;
                                                        }
                                                        gm_tqs5p4n2tq19v t123 = gm_l10;
                                                        gm_tqs5p4n2tq19v t124;
                                                        GM_ST(uint8_t, ((uint8_t *)&t124), ((uint8_t)42ULL));
                                                        ((uint8_t *)&t124)[1] = 1;
                                                        uint8_t t125 = (gm_eqb44cb3cf1n(((uint8_t *)&t123), ((uint8_t *)&t124)));
                                                        if (!t125) {
                                                            goto gm_lb12;
                                                        }
                                                        int32_t t126 = gm_l6;
                                                        int32_t r127; bool o128 = __builtin_add_overflow(t126, ((int32_t)1LL), &r127);
                                                        if (o128) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 51, 21);
                                                        int32_t t129 = r127;
                                                        gm_l6 = t129;
                                                        uint64_t t130 = gm_l7;
                                                        uint64_t r131; bool o132 = __builtin_add_overflow(t130, ((uint64_t)2ULL), &r131);
                                                        if (o132) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 52, 21);
                                                        uint64_t t133 = r131;
                                                        gm_l7 = t133;
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                    {
                                                        {
                                                            void * t134 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t136 = gm_l7;
                                                            if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srceoep1gquqdsq, 53, 27);
                                                            uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)t134) + (uintptr_t)t136 * 1));
                                                            uint8_t t138 = ((t137 == ((uint8_t)42ULL)));
                                                            if (!t138) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t139 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t141 = gm_l7;
                                                            uint64_t r142; bool o143 = __builtin_add_overflow(t141, ((uint64_t)1ULL), &r142);
                                                            if (o143) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 53, 53);
                                                            uint64_t t144 = r142;
                                                            uint8_t t145 = (t144 < t140);
                                                            if (t145) {
                                                                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t139) + (uintptr_t)t144 * 1));
                                                                gm_tqs5p4n2tq19v t147;
                                                                GM_ST(uint8_t, ((uint8_t *)&t147), t146);
                                                                ((uint8_t *)&t147)[1] = 1;
                                                                gm_l11 = t147;
                                                            } else {
                                                                gm_tqs5p4n2tq19v t148;
                                                                memset(&t148, 0, sizeof t148);
                                                                gm_l11 = t148;
                                                            }
                                                            gm_tqs5p4n2tq19v t149 = gm_l11;
                                                            gm_tqs5p4n2tq19v t150;
                                                            GM_ST(uint8_t, ((uint8_t *)&t150), ((uint8_t)47ULL));
                                                            ((uint8_t *)&t150)[1] = 1;
                                                            uint8_t t151 = (gm_eqb44cb3cf1n(((uint8_t *)&t149), ((uint8_t *)&t150)));
                                                            if (!t151) {
                                                                goto gm_lb14;
                                                            }
                                                            int32_t t152 = gm_l6;
                                                            int32_t r153; bool o154 = __builtin_sub_overflow(t152, ((int32_t)1LL), &r153);
                                                            if (o154) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 54, 21);
                                                            int32_t t155 = r153;
                                                            gm_l6 = t155;
                                                            uint64_t t156 = gm_l7;
                                                            uint64_t r157; bool o158 = __builtin_add_overflow(t156, ((uint64_t)2ULL), &r157);
                                                            if (o158) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 55, 21);
                                                            uint64_t t159 = r157;
                                                            gm_l7 = t159;
                                                            goto gm_lb13;
                                                        }
gm_lb14:;
                                                        uint64_t t160 = gm_l7;
                                                        uint64_t r161; bool o162 = __builtin_add_overflow(t160, ((uint64_t)1ULL), &r161);
                                                        if (o162) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 57, 21);
                                                        uint64_t t163 = r161;
                                                        gm_l7 = t163;
                                                    }
gm_lb13:;
                                                }
gm_lb11:;
                                            }
gm_lb10:;
                                        }
                                    }
gm_lb8:;
                                    void * t164 = gm_l1;
                                    void * t165 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t167 = gm_l2;
                                    uint64_t t168 = gm_l7;
                                    uint64_t t169 = (uintptr_t)t167;
                                    uint64_t t170 = (uintptr_t)t168;
                                    if (t169 > t170 || t170 > (uintptr_t)t166) gm_trap_slice(t169, t170, t166, gm_srceoep1gquqdsq, 60, 31);
                                    uint64_t t171 = ((uintptr_t)t168) - (uintptr_t)t167;
                                    gm_b16_8 t172;
                                    GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t165 + (uintptr_t)t167 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
                                    gm_tj63kbqqj2092 t173;
                                    GM_ST(uint8_t, (uint8_t *)&t173 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t173 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t173 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t173 + 24, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t173 + 32, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 8), t172);
                                    gm_b0_1 t174 = gm_f_push_1e500nc_4((void *)NULL, cx, NULL, t164, &t173);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t175 = gm_l7;
                                    gm_l2 = t175;
                                    uint64_t t176 = gm_l2;
                                    gm_l3 = t176;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                uint64_t t177 = gm_l2;
                                uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
                                if (o179) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 64, 13);
                                uint64_t t180 = r178;
                                gm_l2 = t180;
                            }
gm_lb6:;
                        }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_scan_gap_tkq0f9l_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_scan_gap_tkq0f9l F;
    gm_b16_8 gm_l0; /* gap */
    void * gm_l1; /* items */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* ws_start */
    uint8_t gm_l4; /* b */
    uint64_t gm_l5; /* end */
    int32_t gm_l6; /* depth */
    uint64_t gm_l7; /* j */
    GM_STACK_CHECK(&F, 1029u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l8;
    gm_tqs5p4n2tq19v gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l2;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t21 = gm_l2;
                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)t21 * 1));
                gm_l4 = t22;
                uint8_t t23 = gm_l4;
                uint8_t t24 = ((t23 == ((uint8_t)10ULL)));
                if (t24) {
                    void * t25 = gm_l1;
                    gm_tj63kbqqj2092 t26;
                    memset(&t26, 0, sizeof t26);
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                    gm_b0_1 t27 = gm_f_push_1e500nc_4_s8bq5vr((void *)NULL, cx, NULL, t25, &t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t28 = gm_l2;
                    uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
                    if (o30) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 35, 13);
                    uint64_t t31 = r29;
                    gm_l2 = t31;
                    uint64_t t32 = gm_l2;
                    gm_l3 = t32;
                } else {
                    uint8_t t33 = gm_l4;
                    uint8_t t34 = ((t33 == ((uint8_t)59ULL)));
                    if (t34) {
                        void * t35 = gm_l1;
                        gm_tj63kbqqj2092 t36;
                        memset(&t36, 0, sizeof t36);
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
                        gm_b0_1 t37 = gm_f_push_1e500nc_4_s8bq5vr((void *)NULL, cx, NULL, t35, &t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t38 = gm_l2;
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 39, 13);
                        uint64_t t41 = r39;
                        gm_l2 = t41;
                        uint64_t t42 = gm_l2;
                        gm_l3 = t42;
                    } else {
                        {
                            {
                                uint8_t t43 = gm_l4;
                                uint8_t t44 = ((t43 == ((uint8_t)47ULL)));
                                if (!t44) {
                                    goto gm_lb5;
                                }
                                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t47 = gm_l2;
                                uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)1ULL), &r48);
                                if (o49) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 41, 40);
                                uint64_t t50 = r48;
                                uint8_t t51 = (t50 < t46);
                                if (t51) {
                                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)t50 * 1));
                                    gm_tqs5p4n2tq19v t53;
                                    GM_ST(uint8_t, ((uint8_t *)&t53), t52);
                                    ((uint8_t *)&t53)[1] = 1;
                                    gm_l8 = t53;
                                } else {
                                    gm_tqs5p4n2tq19v t54;
                                    memset(&t54, 0, sizeof t54);
                                    gm_l8 = t54;
                                }
                                gm_tqs5p4n2tq19v t55 = gm_l8;
                                gm_tqs5p4n2tq19v t56;
                                GM_ST(uint8_t, ((uint8_t *)&t56), ((uint8_t)47ULL));
                                ((uint8_t *)&t56)[1] = 1;
                                uint8_t t57 = (gm_eqb44cb3cf1n(((uint8_t *)&t55), ((uint8_t *)&t56)));
                                if (!t57) {
                                    goto gm_lb5;
                                }
                                gm_b16_8 t58 = gm_l0;
                                uint64_t t59 = gm_l2;
                                uint64_t t60 = gm_f_line_end_jm825k5(t58, t59);
                                gm_l5 = t60;
                                {
                                    void * t61 = gm_l1;
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t64 = gm_l2;
                                    uint64_t t65 = gm_l5;
                                    uint64_t t66 = (uintptr_t)t64;
                                    uint64_t t67 = (uintptr_t)t65;
                                    if (t66 > t67 || t67 > (uintptr_t)t63) gm_trap_slice(t66, t67, t63, gm_srceoep1gquqdsq, 43, 54);
                                    uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)t64;
                                    gm_b16_8 t69;
                                    GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t62 + (uintptr_t)t64 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
                                    gm_b16_8 t70 = gm_f_trim_end_d3d35bq(t69);
                                    void * t71 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t73 = gm_l3;
                                    uint64_t t74 = gm_l2;
                                    uint64_t t75 = (uintptr_t)t73;
                                    uint64_t t76 = (uintptr_t)t74;
                                    if (t75 > t76 || t76 > (uintptr_t)t72) gm_trap_slice(t75, t76, t72, gm_srceoep1gquqdsq, 43, 72);
                                    uint64_t t77 = ((uintptr_t)t74) - (uintptr_t)t73;
                                    gm_b16_8 t78;
                                    GM_ST(void *, (uint8_t *)&t78, (void *)(((uint8_t *)t71 + (uintptr_t)t73 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(t77));
                                    gm_t6j6smj7qoctu t79;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t70);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t79 + 16), t78);
                                    gm_tj63kbqqj2092 t80;
                                    GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t80 + 8), t79);
                                    gm_b0_1 t81 = gm_f_push_1e500nc_4_s8bq5vr((void *)NULL, cx, NULL, t61, &t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t82 = gm_l5;
                                gm_l2 = t82;
                                uint64_t t83 = gm_l2;
                                gm_l3 = t83;
                                goto gm_lb4;
                            }
gm_lb5:;
                            {
                                {
                                    uint8_t t84 = gm_l4;
                                    uint8_t t85 = ((t84 == ((uint8_t)47ULL)));
                                    if (!t85) {
                                        goto gm_lb7;
                                    }
                                    void * t86 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t88 = gm_l2;
                                    uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                                    if (o90) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 46, 40);
                                    uint64_t t91 = r89;
                                    uint8_t t92 = (t91 < t87);
                                    if (t92) {
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t91 * 1));
                                        gm_tqs5p4n2tq19v t94;
                                        GM_ST(uint8_t, ((uint8_t *)&t94), t93);
                                        ((uint8_t *)&t94)[1] = 1;
                                        gm_l9 = t94;
                                    } else {
                                        gm_tqs5p4n2tq19v t95;
                                        memset(&t95, 0, sizeof t95);
                                        gm_l9 = t95;
                                    }
                                    gm_tqs5p4n2tq19v t96 = gm_l9;
                                    gm_tqs5p4n2tq19v t97;
                                    GM_ST(uint8_t, ((uint8_t *)&t97), ((uint8_t)42ULL));
                                    ((uint8_t *)&t97)[1] = 1;
                                    uint8_t t98 = (gm_eqb44cb3cf1n(((uint8_t *)&t96), ((uint8_t *)&t97)));
                                    if (!t98) {
                                        goto gm_lb7;
                                    }
                                    gm_l6 = ((int32_t)1LL);
                                    uint64_t t99 = gm_l2;
                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)2ULL), &r100);
                                    if (o101) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 48, 18);
                                    uint64_t t102 = r100;
                                    gm_l7 = t102;
                                    {
                                        for (;;) {
                                            int32_t t103 = gm_l6;
                                            uint8_t t104 = (t103 > ((int32_t)0LL));
                                            if (!t104) {
                                                goto gm_lb8;
                                            }
                                            uint64_t t105 = gm_l7;
                                            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t107 = (t105 < t106);
                                            if (!t107) {
                                                goto gm_lb8;
                                            }
                                            {
                                                {
                                                    {
                                                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t110 = gm_l7;
                                                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1));
                                                        uint8_t t112 = ((t111 == ((uint8_t)47ULL)));
                                                        if (!t112) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t113 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t115 = gm_l7;
                                                        uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)1ULL), &r116);
                                                        if (o117) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 50, 46);
                                                        uint64_t t118 = r116;
                                                        uint8_t t119 = (t118 < t114);
                                                        if (t119) {
                                                            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t113) + (uintptr_t)t118 * 1));
                                                            gm_tqs5p4n2tq19v t121;
                                                            GM_ST(uint8_t, ((uint8_t *)&t121), t120);
                                                            ((uint8_t *)&t121)[1] = 1;
                                                            gm_l10 = t121;
                                                        } else {
                                                            gm_tqs5p4n2tq19v t122;
                                                            memset(&t122, 0, sizeof t122);
                                                            gm_l10 = t122;
                                                        }
                                                        gm_tqs5p4n2tq19v t123 = gm_l10;
                                                        gm_tqs5p4n2tq19v t124;
                                                        GM_ST(uint8_t, ((uint8_t *)&t124), ((uint8_t)42ULL));
                                                        ((uint8_t *)&t124)[1] = 1;
                                                        uint8_t t125 = (gm_eqb44cb3cf1n(((uint8_t *)&t123), ((uint8_t *)&t124)));
                                                        if (!t125) {
                                                            goto gm_lb12;
                                                        }
                                                        int32_t t126 = gm_l6;
                                                        int32_t r127; bool o128 = __builtin_add_overflow(t126, ((int32_t)1LL), &r127);
                                                        if (o128) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 51, 21);
                                                        int32_t t129 = r127;
                                                        gm_l6 = t129;
                                                        uint64_t t130 = gm_l7;
                                                        uint64_t r131; bool o132 = __builtin_add_overflow(t130, ((uint64_t)2ULL), &r131);
                                                        if (o132) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 52, 21);
                                                        uint64_t t133 = r131;
                                                        gm_l7 = t133;
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                    {
                                                        {
                                                            void * t134 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t136 = gm_l7;
                                                            if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srceoep1gquqdsq, 53, 27);
                                                            uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)t134) + (uintptr_t)t136 * 1));
                                                            uint8_t t138 = ((t137 == ((uint8_t)42ULL)));
                                                            if (!t138) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t139 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t141 = gm_l7;
                                                            uint64_t r142; bool o143 = __builtin_add_overflow(t141, ((uint64_t)1ULL), &r142);
                                                            if (o143) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 53, 53);
                                                            uint64_t t144 = r142;
                                                            uint8_t t145 = (t144 < t140);
                                                            if (t145) {
                                                                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t139) + (uintptr_t)t144 * 1));
                                                                gm_tqs5p4n2tq19v t147;
                                                                GM_ST(uint8_t, ((uint8_t *)&t147), t146);
                                                                ((uint8_t *)&t147)[1] = 1;
                                                                gm_l11 = t147;
                                                            } else {
                                                                gm_tqs5p4n2tq19v t148;
                                                                memset(&t148, 0, sizeof t148);
                                                                gm_l11 = t148;
                                                            }
                                                            gm_tqs5p4n2tq19v t149 = gm_l11;
                                                            gm_tqs5p4n2tq19v t150;
                                                            GM_ST(uint8_t, ((uint8_t *)&t150), ((uint8_t)47ULL));
                                                            ((uint8_t *)&t150)[1] = 1;
                                                            uint8_t t151 = (gm_eqb44cb3cf1n(((uint8_t *)&t149), ((uint8_t *)&t150)));
                                                            if (!t151) {
                                                                goto gm_lb14;
                                                            }
                                                            int32_t t152 = gm_l6;
                                                            int32_t r153; bool o154 = __builtin_sub_overflow(t152, ((int32_t)1LL), &r153);
                                                            if (o154) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 54, 21);
                                                            int32_t t155 = r153;
                                                            gm_l6 = t155;
                                                            uint64_t t156 = gm_l7;
                                                            uint64_t r157; bool o158 = __builtin_add_overflow(t156, ((uint64_t)2ULL), &r157);
                                                            if (o158) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 55, 21);
                                                            uint64_t t159 = r157;
                                                            gm_l7 = t159;
                                                            goto gm_lb13;
                                                        }
gm_lb14:;
                                                        uint64_t t160 = gm_l7;
                                                        uint64_t r161; bool o162 = __builtin_add_overflow(t160, ((uint64_t)1ULL), &r161);
                                                        if (o162) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 57, 21);
                                                        uint64_t t163 = r161;
                                                        gm_l7 = t163;
                                                    }
gm_lb13:;
                                                }
gm_lb11:;
                                            }
gm_lb10:;
                                        }
                                    }
gm_lb8:;
                                    void * t164 = gm_l1;
                                    void * t165 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t167 = gm_l2;
                                    uint64_t t168 = gm_l7;
                                    uint64_t t169 = (uintptr_t)t167;
                                    uint64_t t170 = (uintptr_t)t168;
                                    if (t169 > t170 || t170 > (uintptr_t)t166) gm_trap_slice(t169, t170, t166, gm_srceoep1gquqdsq, 60, 31);
                                    uint64_t t171 = ((uintptr_t)t168) - (uintptr_t)t167;
                                    gm_b16_8 t172;
                                    GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t165 + (uintptr_t)t167 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
                                    gm_tj63kbqqj2092 t173;
                                    GM_ST(uint8_t, (uint8_t *)&t173 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t173 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t173 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t173 + 24, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t173 + 32, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 8), t172);
                                    gm_b0_1 t174 = gm_f_push_1e500nc_4_s8bq5vr((void *)NULL, cx, NULL, t164, &t173);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t175 = gm_l7;
                                    gm_l2 = t175;
                                    uint64_t t176 = gm_l2;
                                    gm_l3 = t176;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                uint64_t t177 = gm_l2;
                                uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
                                if (o179) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 64, 13);
                                uint64_t t180 = r178;
                                gm_l2 = t180;
                            }
gm_lb6:;
                        }
gm_lb4:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_scan_gap_tkq0f9l_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1) {
    struct gm_fr_scan_gap_tkq0f9l F;
    gm_b16_8 gm_l0; /* gap */
    void * gm_l1; /* items */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* ws_start */
    uint8_t gm_l4; /* b */
    uint64_t gm_l5; /* end */
    int32_t gm_l6; /* depth */
    uint64_t gm_l7; /* j */
    GM_STACK_CHECK(&F, 1029u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l8;
    gm_tqs5p4n2tq19v gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    gm_l2 = ((uint64_t)0ULL);
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t16 = gm_l2;
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            uint8_t t18 = (t16 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t21 = gm_l2;
                uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)t21 * 1));
                gm_l4 = t22;
                uint8_t t23 = gm_l4;
                uint8_t t24 = ((t23 == ((uint8_t)10ULL)));
                if (t24) {
                    void * t25 = gm_l1;
                    gm_tj63kbqqj2092 t26;
                    memset(&t26, 0, sizeof t26);
                    GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)2ULL));
                    gm_b0_1 t27 = gm_f_push_1e500nc_4_sso7d0d((void *)NULL, cx, NULL, t25, &t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t28 = gm_l2;
                    uint64_t r29; bool o30 = __builtin_add_overflow(t28, ((uint64_t)1ULL), &r29);
                    if (o30) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 35, 13);
                    uint64_t t31 = r29;
                    gm_l2 = t31;
                    uint64_t t32 = gm_l2;
                    gm_l3 = t32;
                } else {
                    uint8_t t33 = gm_l4;
                    uint8_t t34 = ((t33 == ((uint8_t)59ULL)));
                    if (t34) {
                        void * t35 = gm_l1;
                        gm_tj63kbqqj2092 t36;
                        memset(&t36, 0, sizeof t36);
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)1ULL));
                        gm_b0_1 t37 = gm_f_push_1e500nc_4_sso7d0d((void *)NULL, cx, NULL, t35, &t36);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint64_t t38 = gm_l2;
                        uint64_t r39; bool o40 = __builtin_add_overflow(t38, ((uint64_t)1ULL), &r39);
                        if (o40) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 39, 13);
                        uint64_t t41 = r39;
                        gm_l2 = t41;
                        uint64_t t42 = gm_l2;
                        gm_l3 = t42;
                    } else {
                        {
                            {
                                uint8_t t43 = gm_l4;
                                uint8_t t44 = ((t43 == ((uint8_t)47ULL)));
                                if (!t44) {
                                    goto gm_lb5;
                                }
                                void * t45 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t47 = gm_l2;
                                uint64_t r48; bool o49 = __builtin_add_overflow(t47, ((uint64_t)1ULL), &r48);
                                if (o49) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 41, 40);
                                uint64_t t50 = r48;
                                uint8_t t51 = (t50 < t46);
                                if (t51) {
                                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t45) + (uintptr_t)t50 * 1));
                                    gm_tqs5p4n2tq19v t53;
                                    GM_ST(uint8_t, ((uint8_t *)&t53), t52);
                                    ((uint8_t *)&t53)[1] = 1;
                                    gm_l8 = t53;
                                } else {
                                    gm_tqs5p4n2tq19v t54;
                                    memset(&t54, 0, sizeof t54);
                                    gm_l8 = t54;
                                }
                                gm_tqs5p4n2tq19v t55 = gm_l8;
                                gm_tqs5p4n2tq19v t56;
                                GM_ST(uint8_t, ((uint8_t *)&t56), ((uint8_t)47ULL));
                                ((uint8_t *)&t56)[1] = 1;
                                uint8_t t57 = (gm_eqb44cb3cf1n(((uint8_t *)&t55), ((uint8_t *)&t56)));
                                if (!t57) {
                                    goto gm_lb5;
                                }
                                gm_b16_8 t58 = gm_l0;
                                uint64_t t59 = gm_l2;
                                uint64_t t60 = gm_f_line_end_jm825k5(t58, t59);
                                gm_l5 = t60;
                                {
                                    void * t61 = gm_l1;
                                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t64 = gm_l2;
                                    uint64_t t65 = gm_l5;
                                    uint64_t t66 = (uintptr_t)t64;
                                    uint64_t t67 = (uintptr_t)t65;
                                    if (t66 > t67 || t67 > (uintptr_t)t63) gm_trap_slice(t66, t67, t63, gm_srceoep1gquqdsq, 43, 54);
                                    uint64_t t68 = ((uintptr_t)t65) - (uintptr_t)t64;
                                    gm_b16_8 t69;
                                    GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t62 + (uintptr_t)t64 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
                                    gm_b16_8 t70 = gm_f_trim_end_d3d35bq(t69);
                                    void * t71 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t73 = gm_l3;
                                    uint64_t t74 = gm_l2;
                                    uint64_t t75 = (uintptr_t)t73;
                                    uint64_t t76 = (uintptr_t)t74;
                                    if (t75 > t76 || t76 > (uintptr_t)t72) gm_trap_slice(t75, t76, t72, gm_srceoep1gquqdsq, 43, 72);
                                    uint64_t t77 = ((uintptr_t)t74) - (uintptr_t)t73;
                                    gm_b16_8 t78;
                                    GM_ST(void *, (uint8_t *)&t78, (void *)(((uint8_t *)t71 + (uintptr_t)t73 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(t77));
                                    gm_t6j6smj7qoctu t79;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t79 + 0), t70);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t79 + 16), t78);
                                    gm_tj63kbqqj2092 t80;
                                    GM_ST(uint8_t, (uint8_t *)&t80 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t80 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t80 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t80 + 8), t79);
                                    gm_b0_1 t81 = gm_f_push_1e500nc_4_sso7d0d((void *)NULL, cx, NULL, t61, &t80);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint64_t t82 = gm_l5;
                                gm_l2 = t82;
                                uint64_t t83 = gm_l2;
                                gm_l3 = t83;
                                goto gm_lb4;
                            }
gm_lb5:;
                            {
                                {
                                    uint8_t t84 = gm_l4;
                                    uint8_t t85 = ((t84 == ((uint8_t)47ULL)));
                                    if (!t85) {
                                        goto gm_lb7;
                                    }
                                    void * t86 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t88 = gm_l2;
                                    uint64_t r89; bool o90 = __builtin_add_overflow(t88, ((uint64_t)1ULL), &r89);
                                    if (o90) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 46, 40);
                                    uint64_t t91 = r89;
                                    uint8_t t92 = (t91 < t87);
                                    if (t92) {
                                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t86) + (uintptr_t)t91 * 1));
                                        gm_tqs5p4n2tq19v t94;
                                        GM_ST(uint8_t, ((uint8_t *)&t94), t93);
                                        ((uint8_t *)&t94)[1] = 1;
                                        gm_l9 = t94;
                                    } else {
                                        gm_tqs5p4n2tq19v t95;
                                        memset(&t95, 0, sizeof t95);
                                        gm_l9 = t95;
                                    }
                                    gm_tqs5p4n2tq19v t96 = gm_l9;
                                    gm_tqs5p4n2tq19v t97;
                                    GM_ST(uint8_t, ((uint8_t *)&t97), ((uint8_t)42ULL));
                                    ((uint8_t *)&t97)[1] = 1;
                                    uint8_t t98 = (gm_eqb44cb3cf1n(((uint8_t *)&t96), ((uint8_t *)&t97)));
                                    if (!t98) {
                                        goto gm_lb7;
                                    }
                                    gm_l6 = ((int32_t)1LL);
                                    uint64_t t99 = gm_l2;
                                    uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)2ULL), &r100);
                                    if (o101) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 48, 18);
                                    uint64_t t102 = r100;
                                    gm_l7 = t102;
                                    {
                                        for (;;) {
                                            int32_t t103 = gm_l6;
                                            uint8_t t104 = (t103 > ((int32_t)0LL));
                                            if (!t104) {
                                                goto gm_lb8;
                                            }
                                            uint64_t t105 = gm_l7;
                                            uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                            uint8_t t107 = (t105 < t106);
                                            if (!t107) {
                                                goto gm_lb8;
                                            }
                                            {
                                                {
                                                    {
                                                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t110 = gm_l7;
                                                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)t110 * 1));
                                                        uint8_t t112 = ((t111 == ((uint8_t)47ULL)));
                                                        if (!t112) {
                                                            goto gm_lb12;
                                                        }
                                                        void * t113 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                        uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                        uint64_t t115 = gm_l7;
                                                        uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)1ULL), &r116);
                                                        if (o117) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 50, 46);
                                                        uint64_t t118 = r116;
                                                        uint8_t t119 = (t118 < t114);
                                                        if (t119) {
                                                            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t113) + (uintptr_t)t118 * 1));
                                                            gm_tqs5p4n2tq19v t121;
                                                            GM_ST(uint8_t, ((uint8_t *)&t121), t120);
                                                            ((uint8_t *)&t121)[1] = 1;
                                                            gm_l10 = t121;
                                                        } else {
                                                            gm_tqs5p4n2tq19v t122;
                                                            memset(&t122, 0, sizeof t122);
                                                            gm_l10 = t122;
                                                        }
                                                        gm_tqs5p4n2tq19v t123 = gm_l10;
                                                        gm_tqs5p4n2tq19v t124;
                                                        GM_ST(uint8_t, ((uint8_t *)&t124), ((uint8_t)42ULL));
                                                        ((uint8_t *)&t124)[1] = 1;
                                                        uint8_t t125 = (gm_eqb44cb3cf1n(((uint8_t *)&t123), ((uint8_t *)&t124)));
                                                        if (!t125) {
                                                            goto gm_lb12;
                                                        }
                                                        int32_t t126 = gm_l6;
                                                        int32_t r127; bool o128 = __builtin_add_overflow(t126, ((int32_t)1LL), &r127);
                                                        if (o128) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 51, 21);
                                                        int32_t t129 = r127;
                                                        gm_l6 = t129;
                                                        uint64_t t130 = gm_l7;
                                                        uint64_t r131; bool o132 = __builtin_add_overflow(t130, ((uint64_t)2ULL), &r131);
                                                        if (o132) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 52, 21);
                                                        uint64_t t133 = r131;
                                                        gm_l7 = t133;
                                                        goto gm_lb11;
                                                    }
gm_lb12:;
                                                    {
                                                        {
                                                            void * t134 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t136 = gm_l7;
                                                            if ((uintptr_t)t136 >= (uintptr_t)(t135)) gm_trap_index((uintptr_t)t136, t135, gm_srceoep1gquqdsq, 53, 27);
                                                            uint8_t t137 = GM_LD(uint8_t, (((uint8_t *)t134) + (uintptr_t)t136 * 1));
                                                            uint8_t t138 = ((t137 == ((uint8_t)42ULL)));
                                                            if (!t138) {
                                                                goto gm_lb14;
                                                            }
                                                            void * t139 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                                            uint64_t t141 = gm_l7;
                                                            uint64_t r142; bool o143 = __builtin_add_overflow(t141, ((uint64_t)1ULL), &r142);
                                                            if (o143) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 53, 53);
                                                            uint64_t t144 = r142;
                                                            uint8_t t145 = (t144 < t140);
                                                            if (t145) {
                                                                uint8_t t146 = GM_LD(uint8_t, (((uint8_t *)t139) + (uintptr_t)t144 * 1));
                                                                gm_tqs5p4n2tq19v t147;
                                                                GM_ST(uint8_t, ((uint8_t *)&t147), t146);
                                                                ((uint8_t *)&t147)[1] = 1;
                                                                gm_l11 = t147;
                                                            } else {
                                                                gm_tqs5p4n2tq19v t148;
                                                                memset(&t148, 0, sizeof t148);
                                                                gm_l11 = t148;
                                                            }
                                                            gm_tqs5p4n2tq19v t149 = gm_l11;
                                                            gm_tqs5p4n2tq19v t150;
                                                            GM_ST(uint8_t, ((uint8_t *)&t150), ((uint8_t)47ULL));
                                                            ((uint8_t *)&t150)[1] = 1;
                                                            uint8_t t151 = (gm_eqb44cb3cf1n(((uint8_t *)&t149), ((uint8_t *)&t150)));
                                                            if (!t151) {
                                                                goto gm_lb14;
                                                            }
                                                            int32_t t152 = gm_l6;
                                                            int32_t r153; bool o154 = __builtin_sub_overflow(t152, ((int32_t)1LL), &r153);
                                                            if (o154) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 54, 21);
                                                            int32_t t155 = r153;
                                                            gm_l6 = t155;
                                                            uint64_t t156 = gm_l7;
                                                            uint64_t r157; bool o158 = __builtin_add_overflow(t156, ((uint64_t)2ULL), &r157);
                                                            if (o158) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 55, 21);
                                                            uint64_t t159 = r157;
                                                            gm_l7 = t159;
                                                            goto gm_lb13;
                                                        }
gm_lb14:;
                                                        uint64_t t160 = gm_l7;
                                                        uint64_t r161; bool o162 = __builtin_add_overflow(t160, ((uint64_t)1ULL), &r161);
                                                        if (o162) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 57, 21);
                                                        uint64_t t163 = r161;
                                                        gm_l7 = t163;
                                                    }
gm_lb13:;
                                                }
gm_lb11:;
                                            }
gm_lb10:;
                                        }
                                    }
gm_lb8:;
                                    void * t164 = gm_l1;
                                    void * t165 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                    uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                    uint64_t t167 = gm_l2;
                                    uint64_t t168 = gm_l7;
                                    uint64_t t169 = (uintptr_t)t167;
                                    uint64_t t170 = (uintptr_t)t168;
                                    if (t169 > t170 || t170 > (uintptr_t)t166) gm_trap_slice(t169, t170, t166, gm_srceoep1gquqdsq, 60, 31);
                                    uint64_t t171 = ((uintptr_t)t168) - (uintptr_t)t167;
                                    gm_b16_8 t172;
                                    GM_ST(void *, (uint8_t *)&t172, (void *)(((uint8_t *)t165 + (uintptr_t)t167 * 1)));
                                    GM_ST(uintptr_t, (uint8_t *)&t172 + 8, (uintptr_t)(t171));
                                    gm_tj63kbqqj2092 t173;
                                    GM_ST(uint8_t, (uint8_t *)&t173 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t173 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t173 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t173 + 24, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t173 + 32, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t173 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_b16_8, ((uint8_t *)&t173 + 8), t172);
                                    gm_b0_1 t174 = gm_f_push_1e500nc_4_sso7d0d((void *)NULL, cx, NULL, t164, &t173);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t175 = gm_l7;
                                    gm_l2 = t175;
                                    uint64_t t176 = gm_l2;
                                    gm_l3 = t176;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                uint64_t t177 = gm_l2;
                                uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
                                if (o179) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 64, 13);
                                uint64_t t180 = r178;
                                gm_l2 = t180;
                            }
gm_lb6:;
                        }
gm_lb4:;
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
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_operator_e41epnv(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_starts_with_operator_e41epnv F;
    gm_b16_8 gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 590u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    uint8_t gm_l3;
    gm_tf5srh4mp4b3i gm_l4;
    uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)a0) + 34));
    if (t5) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)a0) + 35));
        gm_l2 = t6;
    }
    uint8_t t7 = gm_l2;
    if (t7) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 16));
    gm_l1 = t8;
    {
        gm_b16_8 t9 = gm_l1;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sgpdmvc9s0d2p));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(2));
        gm_b16_8 t11;
        GM_ST(void *, (uint8_t *)&t11, (void *)(gm_svbhcvlahd4n2));
        GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(2));
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(gm_s1c4sfff8ac39));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(6));
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sidtn67sdk4e0));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(6));
        gm_t0uuhaljsf410 t14;
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 0), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 16), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 32), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t14 + 48), t13);
        uint8_t t15 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t14) + 0, ((uint8_t *)&t9))) t15 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t14) + 16, ((uint8_t *)&t9))) t15 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t14) + 32, ((uint8_t *)&t9))) t15 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t14) + 48, ((uint8_t *)&t9))) t15 = 1;
        uint8_t t16 = (uint8_t)(t15);
        if (t16) {
            F.ret = ((uint8_t)1);
            goto gm_fret;
        }
    }
    {
        gm_b16_8 t17 = gm_l1;
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sf9a2kg3eo1gs));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(1));
        gm_b16_8 t19;
        GM_ST(void *, (uint8_t *)&t19, (void *)(gm_sfqk3rro4g7t0));
        GM_ST(uintptr_t, (uint8_t *)&t19 + 8, (uintptr_t)(1));
        gm_b16_8 t20;
        GM_ST(void *, (uint8_t *)&t20, (void *)(gm_srs1vrn2uaams));
        GM_ST(uintptr_t, (uint8_t *)&t20 + 8, (uintptr_t)(1));
        gm_b16_8 t21;
        GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sfi2ha42r1nr2));
        GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(1));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_seccpktgmrevt));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(1));
        gm_b16_8 t23;
        GM_ST(void *, (uint8_t *)&t23, (void *)(gm_soqt3jnmovq5l));
        GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(3));
        gm_b16_8 t24;
        GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sjfg2291kjugh));
        GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(3));
        gm_b16_8 t25;
        GM_ST(void *, (uint8_t *)&t25, (void *)(gm_sl3q52ep6aa53));
        GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(1));
        gm_b16_8 t26;
        GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sc8o4oaph9gbr));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(1));
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_spod3tmkh25up));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(1));
        gm_tk6rvhh54g86p t28;
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 16), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 32), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 48), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 64), t22);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 80), t23);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 96), t24);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 112), t25);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 128), t26);
        GM_ST(gm_b16_8, ((uint8_t *)&t28 + 144), t27);
        uint8_t t29 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 0, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 16, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 32, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 48, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 64, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 80, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 96, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 112, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 128, ((uint8_t *)&t17))) t29 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t28) + 144, ((uint8_t *)&t17))) t29 = 1;
        uint8_t t30 = (uint8_t)(t29);
        if (t30) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
    }
    gm_b16_8 t31;
    GM_ST(void *, (uint8_t *)&t31, (void *)(gm_sec6dmbivc7bs));
    GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(12));
    void * t32 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t33, gm_srceoep1gquqdsq, 160, 29);
    uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)t32) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_tf5srh4mp4b3i t35 = gm_f_index_of_hdeg351(t31, t34);
    gm_l4 = t35;
    {
        {
            uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
            if (t36) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 160, 5);
    }
gm_lb1:;
    uint8_t t37 = gm_l3;
    F.ret = t37;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_starts_with_operator_e41epnv_c(gm_t88jm1dgsmkjs a0) { return gm_f_starts_with_operator_e41epnv(&a0); }
inline __attribute__((aligned(4))) uint8_t gm_f_would_merge_44g1m96(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_would_merge_44g1m96 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    void * gm_l2; /* cache */
    uint8_t gm_l3; /* x */
    uint8_t gm_l4; /* y */
    uint8_t gm_l5; /* known */
    uint8_t gm_l6; /* merges */
    GM_STACK_CHECK(&F, 408u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    uint8_t gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    gm_tqs5p4n2tq19v gm_l13;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
        gm_l7 = t13;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t x20 = t17;
    uint64_t r18 = (uint64_t)(x20 - ((uint64_t)1ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 83, 12);
    uint64_t t21 = r18;
    if ((uintptr_t)t21 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t21, t16, gm_srceoep1gquqdsq, 83, 10);
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t21 * 1));
    gm_l3 = t22;
    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_srceoep1gquqdsq, 84, 10);
    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_l4 = t25;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3dq62rrli9));
    uint8_t t27 = gm_l3;
    gm_tf5srh4mp4b3i t28 = gm_f_index_of_hdeg351(t26, t27);
    gm_l10 = t28;
    {
        {
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
            if (t29) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 86, 8);
    }
gm_lb1:;
    uint8_t t30 = gm_l9;
    if (t30) {
        gm_l8 = ((uint8_t)1);
    } else {
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3dq62rrli9));
        uint8_t t32 = gm_l4;
        gm_tf5srh4mp4b3i t33 = gm_f_index_of_hdeg351(t31, t32);
        gm_l12 = t33;
        {
            {
                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (t34) {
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
            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 86, 40);
        }
gm_lb4:;
        uint8_t t35 = gm_l11;
        gm_l8 = t35;
    }
    uint8_t t36 = gm_l8;
    if (t36) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t37 = gm_l2;
            gm_b16_8 t38 = gm_l0;
            gm_b16_8 t39 = gm_l1;
            gm_t6j6smj7qoctu t40;
            GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t40 + 16), t39);
            gm_tqs5p4n2tq19v t41 = gm_f_get_t1u93iu(t37, &t40);
            gm_l13 = t41;
            uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l13))[1] != 0);
            if (!t42) {
                goto gm_lb8;
            }
            uint8_t t43 = GM_LD(uint8_t, ((uint8_t *)&gm_l13));
            gm_l5 = t43;
            uint8_t t44 = gm_l5;
            F.ret = t44;
            goto gm_fret;
        }
gm_lb8:;
    }
gm_lb7:;
    gm_b16_8 t45 = gm_l0;
    gm_b16_8 t46 = gm_l1;
    uint8_t t47 = gm_f_lexes_apart_9scqa7n((void *)NULL, cx, NULL, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t47;
    void * t48 = gm_l2;
    gm_b16_8 t49 = gm_l0;
    gm_b16_8 t50 = gm_l1;
    gm_t6j6smj7qoctu t51;
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t49);
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t50);
    uint8_t t52 = gm_l6;
    gm_b0_1 t53 = gm_f_put_fmu1emq((void *)NULL, cx, NULL, t48, &t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t54 = gm_l6;
    F.ret = t54;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_would_merge_44g1m96_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_would_merge_44g1m96 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    void * gm_l2; /* cache */
    uint8_t gm_l3; /* x */
    uint8_t gm_l4; /* y */
    uint8_t gm_l5; /* known */
    uint8_t gm_l6; /* merges */
    GM_STACK_CHECK(&F, 408u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    uint8_t gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    gm_tqs5p4n2tq19v gm_l13;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
        gm_l7 = t13;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t x20 = t17;
    uint64_t r18 = (uint64_t)(x20 - ((uint64_t)1ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 83, 12);
    uint64_t t21 = r18;
    if ((uintptr_t)t21 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t21, t16, gm_srceoep1gquqdsq, 83, 10);
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t21 * 1));
    gm_l3 = t22;
    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_srceoep1gquqdsq, 84, 10);
    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_l4 = t25;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3dq62rrli9));
    uint8_t t27 = gm_l3;
    gm_tf5srh4mp4b3i t28 = gm_f_index_of_hdeg351(t26, t27);
    gm_l10 = t28;
    {
        {
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
            if (t29) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 86, 8);
    }
gm_lb1:;
    uint8_t t30 = gm_l9;
    if (t30) {
        gm_l8 = ((uint8_t)1);
    } else {
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3dq62rrli9));
        uint8_t t32 = gm_l4;
        gm_tf5srh4mp4b3i t33 = gm_f_index_of_hdeg351(t31, t32);
        gm_l12 = t33;
        {
            {
                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (t34) {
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
            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 86, 40);
        }
gm_lb4:;
        uint8_t t35 = gm_l11;
        gm_l8 = t35;
    }
    uint8_t t36 = gm_l8;
    if (t36) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t37 = gm_l2;
            gm_b16_8 t38 = gm_l0;
            gm_b16_8 t39 = gm_l1;
            gm_t6j6smj7qoctu t40;
            GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t40 + 16), t39);
            gm_tqs5p4n2tq19v t41 = gm_f_get_t1u93iu(t37, &t40);
            gm_l13 = t41;
            uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l13))[1] != 0);
            if (!t42) {
                goto gm_lb8;
            }
            uint8_t t43 = GM_LD(uint8_t, ((uint8_t *)&gm_l13));
            gm_l5 = t43;
            uint8_t t44 = gm_l5;
            F.ret = t44;
            goto gm_fret;
        }
gm_lb8:;
    }
gm_lb7:;
    gm_b16_8 t45 = gm_l0;
    gm_b16_8 t46 = gm_l1;
    uint8_t t47 = gm_f_lexes_apart_9scqa7n_s8bq5vr((void *)NULL, cx, NULL, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t47;
    void * t48 = gm_l2;
    gm_b16_8 t49 = gm_l0;
    gm_b16_8 t50 = gm_l1;
    gm_t6j6smj7qoctu t51;
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t49);
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t50);
    uint8_t t52 = gm_l6;
    gm_b0_1 t53 = gm_f_put_fmu1emq_s8bq5vr((void *)NULL, cx, NULL, t48, &t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t54 = gm_l6;
    F.ret = t54;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_would_merge_44g1m96_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, void * a2) {
    struct gm_fr_would_merge_44g1m96 F;
    gm_b16_8 gm_l0; /* a */
    gm_b16_8 gm_l1; /* b */
    void * gm_l2; /* cache */
    uint8_t gm_l3; /* x */
    uint8_t gm_l4; /* y */
    uint8_t gm_l5; /* known */
    uint8_t gm_l6; /* merges */
    GM_STACK_CHECK(&F, 408u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    gm_tf5srh4mp4b3i gm_l10;
    uint8_t gm_l11;
    gm_tf5srh4mp4b3i gm_l12;
    gm_tqs5p4n2tq19v gm_l13;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t13 = ((t12 == ((uint64_t)0ULL)));
        gm_l7 = t13;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t15 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t x20 = t17;
    uint64_t r18 = (uint64_t)(x20 - ((uint64_t)1ULL)); bool o19 = r18 > x20;
    if (o19) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 83, 12);
    uint64_t t21 = r18;
    if ((uintptr_t)t21 >= (uintptr_t)(t16)) gm_trap_index((uintptr_t)t21, t16, gm_srceoep1gquqdsq, 83, 10);
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t15) + (uintptr_t)t21 * 1));
    gm_l3 = t22;
    void * t23 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t24, gm_srceoep1gquqdsq, 84, 10);
    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)((uint64_t)0ULL) * 1));
    gm_l4 = t25;
    gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3dq62rrli9));
    uint8_t t27 = gm_l3;
    gm_tf5srh4mp4b3i t28 = gm_f_index_of_hdeg351(t26, t27);
    gm_l10 = t28;
    {
        {
            uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l10))[8] != 0);
            if (t29) {
                goto gm_lb2;
            }
            gm_l9 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l9 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 86, 8);
    }
gm_lb1:;
    uint8_t t30 = gm_l9;
    if (t30) {
        gm_l8 = ((uint8_t)1);
    } else {
        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)gm_c3dq62rrli9));
        uint8_t t32 = gm_l4;
        gm_tf5srh4mp4b3i t33 = gm_f_index_of_hdeg351(t31, t32);
        gm_l12 = t33;
        {
            {
                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (t34) {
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
            gm_trap("no match arm matched the scrutinee", gm_srceoep1gquqdsq, 86, 40);
        }
gm_lb4:;
        uint8_t t35 = gm_l11;
        gm_l8 = t35;
    }
    uint8_t t36 = gm_l8;
    if (t36) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t37 = gm_l2;
            gm_b16_8 t38 = gm_l0;
            gm_b16_8 t39 = gm_l1;
            gm_t6j6smj7qoctu t40;
            GM_ST(gm_b16_8, ((uint8_t *)&t40 + 0), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t40 + 16), t39);
            gm_tqs5p4n2tq19v t41 = gm_f_get_t1u93iu(t37, &t40);
            gm_l13 = t41;
            uint8_t t42 = (uint8_t)((((uint8_t *)&gm_l13))[1] != 0);
            if (!t42) {
                goto gm_lb8;
            }
            uint8_t t43 = GM_LD(uint8_t, ((uint8_t *)&gm_l13));
            gm_l5 = t43;
            uint8_t t44 = gm_l5;
            F.ret = t44;
            goto gm_fret;
        }
gm_lb8:;
    }
gm_lb7:;
    gm_b16_8 t45 = gm_l0;
    gm_b16_8 t46 = gm_l1;
    uint8_t t47 = gm_f_lexes_apart_9scqa7n_sso7d0d((void *)NULL, cx, NULL, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l6 = t47;
    void * t48 = gm_l2;
    gm_b16_8 t49 = gm_l0;
    gm_b16_8 t50 = gm_l1;
    gm_t6j6smj7qoctu t51;
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t49);
    GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t50);
    uint8_t t52 = gm_l6;
    gm_b0_1 t53 = gm_f_put_fmu1emq_sso7d0d((void *)NULL, cx, NULL, t48, &t51, t52);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t54 = gm_l6;
    F.ret = t54;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_write_line_string_52gkeoc(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_write_line_string_52gkeoc F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    uint64_t gm_l2; /* col */
    gm_b16_8 gm_l3; /* rest */
    uint64_t gm_l4; /* end */
    gm_b16_8 gm_l5; /* line */
    GM_STACK_CHECK(&F, 545u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t8 = gm_l0;
    uint64_t t9 = gm_f_out_column_hr4hgng(t8);
    gm_l2 = t9;
    gm_b16_8 t10 = gm_l1;
    gm_l3 = t10;
    {
        for (;;) {
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t11 > ((uint64_t)0ULL));
            if (!t12) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t13 = gm_l3;
                uint64_t t14 = gm_f_line_end_jm825k5(t13, ((uint64_t)0ULL));
                gm_l4 = t14;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t17 = (!(t15 == t16));
                if (t17) {
                    void * t18 = gm_l0;
                    gm_b0_1 t19 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t18, ((uint8_t)10ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t20 = gm_l0;
                    uint64_t t21 = gm_l2;
                    gm_b0_1 t22 = gm_f_push_spaces_732bua4((void *)NULL, cx, NULL, t20, t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t25 = gm_l4;
                uint64_t t26 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t27 = (uintptr_t)t25;
                if (t26 > t27 || t27 > (uintptr_t)t24) gm_trap_slice(t26, t27, t24, gm_srceoep1gquqdsq, 477, 17);
                uint64_t t28 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t23 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
                gm_l5 = t29;
                gm_b16_8 t30 = gm_l5;
                gm_b16_8 t31;
                GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s48ashbog6rv5));
                GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
                uint8_t t32 = gm_f_ends_with_biriu5l(t30, t31);
                if (t32) {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t x38 = t35;
                    uint64_t r36 = (uint64_t)(x38 - ((uint64_t)1ULL)); bool o37 = r36 > x38;
                    if (o37) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 478, 49);
                    uint64_t t39 = r36;
                    uint64_t t40 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t41 = (uintptr_t)t39;
                    if (t40 > t41 || t41 > (uintptr_t)t34) gm_trap_slice(t40, t41, t34, gm_srceoep1gquqdsq, 478, 42);
                    uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t43;
                    GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t33 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
                    gm_l5 = t43;
                }
                void * t44 = gm_l0;
                gm_b16_8 t45 = gm_l5;
                gm_b0_1 t46 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t49 = gm_l4;
                uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                if (o51) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 480, 22);
                uint64_t t52 = r50;
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t54 = (t52 < t53 ? t52 : t53);
                uint64_t t55 = (uintptr_t)t54;
                uint64_t t56 = (uintptr_t)t48;
                if (t55 > t56 || t56 > (uintptr_t)t48) gm_trap_slice(t55, t56, t48, gm_srceoep1gquqdsq, 480, 16);
                uint64_t t57 = ((uintptr_t)t48) - (uintptr_t)t54;
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t47 + (uintptr_t)t54 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                gm_l3 = t58;
                {
                    for (;;) {
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t60 = (t59 > ((uint64_t)0ULL));
                        if (!t60) {
                            goto gm_lb4;
                        }
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 1));
                        gm_tqs5p4n2tq19v t64;
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)32ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 1), ((uint8_t)9ULL));
                        uint8_t t65 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 0, ((uint8_t *)&t63))) t65 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 1, ((uint8_t *)&t63))) t65 = 1;
                        uint8_t t66 = (uint8_t)(t65);
                        if (!t66) {
                            goto gm_lb4;
                        }
                        {
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t69 = (uintptr_t)((uint64_t)1ULL);
                            uint64_t t70 = (uintptr_t)t68;
                            if (t69 > t70 || t70 > (uintptr_t)t68) gm_trap_slice(t69, t70, t68, gm_srceoep1gquqdsq, 481, 64);
                            uint64_t t71 = ((uintptr_t)t68) - (uintptr_t)((uint64_t)1ULL);
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t67 + (uintptr_t)((uint64_t)1ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                            gm_l3 = t72;
                        }
gm_lb6:;
                    }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_line_string_52gkeoc_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_write_line_string_52gkeoc F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    uint64_t gm_l2; /* col */
    gm_b16_8 gm_l3; /* rest */
    uint64_t gm_l4; /* end */
    gm_b16_8 gm_l5; /* line */
    GM_STACK_CHECK(&F, 545u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t8 = gm_l0;
    uint64_t t9 = gm_f_out_column_hr4hgng(t8);
    gm_l2 = t9;
    gm_b16_8 t10 = gm_l1;
    gm_l3 = t10;
    {
        for (;;) {
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t11 > ((uint64_t)0ULL));
            if (!t12) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t13 = gm_l3;
                uint64_t t14 = gm_f_line_end_jm825k5(t13, ((uint64_t)0ULL));
                gm_l4 = t14;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t17 = (!(t15 == t16));
                if (t17) {
                    void * t18 = gm_l0;
                    gm_b0_1 t19 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t18, ((uint8_t)10ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t20 = gm_l0;
                    uint64_t t21 = gm_l2;
                    gm_b0_1 t22 = gm_f_push_spaces_732bua4_s8bq5vr((void *)NULL, cx, NULL, t20, t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t25 = gm_l4;
                uint64_t t26 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t27 = (uintptr_t)t25;
                if (t26 > t27 || t27 > (uintptr_t)t24) gm_trap_slice(t26, t27, t24, gm_srceoep1gquqdsq, 477, 17);
                uint64_t t28 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t23 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
                gm_l5 = t29;
                gm_b16_8 t30 = gm_l5;
                gm_b16_8 t31;
                GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s48ashbog6rv5));
                GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
                uint8_t t32 = gm_f_ends_with_biriu5l(t30, t31);
                if (t32) {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t x38 = t35;
                    uint64_t r36 = (uint64_t)(x38 - ((uint64_t)1ULL)); bool o37 = r36 > x38;
                    if (o37) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 478, 49);
                    uint64_t t39 = r36;
                    uint64_t t40 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t41 = (uintptr_t)t39;
                    if (t40 > t41 || t41 > (uintptr_t)t34) gm_trap_slice(t40, t41, t34, gm_srceoep1gquqdsq, 478, 42);
                    uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t43;
                    GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t33 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
                    gm_l5 = t43;
                }
                void * t44 = gm_l0;
                gm_b16_8 t45 = gm_l5;
                gm_b0_1 t46 = gm_f_extend_0cs85gs_s8bq5vr((void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t49 = gm_l4;
                uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                if (o51) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 480, 22);
                uint64_t t52 = r50;
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t54 = (t52 < t53 ? t52 : t53);
                uint64_t t55 = (uintptr_t)t54;
                uint64_t t56 = (uintptr_t)t48;
                if (t55 > t56 || t56 > (uintptr_t)t48) gm_trap_slice(t55, t56, t48, gm_srceoep1gquqdsq, 480, 16);
                uint64_t t57 = ((uintptr_t)t48) - (uintptr_t)t54;
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t47 + (uintptr_t)t54 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                gm_l3 = t58;
                {
                    for (;;) {
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t60 = (t59 > ((uint64_t)0ULL));
                        if (!t60) {
                            goto gm_lb4;
                        }
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 1));
                        gm_tqs5p4n2tq19v t64;
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)32ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 1), ((uint8_t)9ULL));
                        uint8_t t65 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 0, ((uint8_t *)&t63))) t65 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 1, ((uint8_t *)&t63))) t65 = 1;
                        uint8_t t66 = (uint8_t)(t65);
                        if (!t66) {
                            goto gm_lb4;
                        }
                        {
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t69 = (uintptr_t)((uint64_t)1ULL);
                            uint64_t t70 = (uintptr_t)t68;
                            if (t69 > t70 || t70 > (uintptr_t)t68) gm_trap_slice(t69, t70, t68, gm_srceoep1gquqdsq, 481, 64);
                            uint64_t t71 = ((uintptr_t)t68) - (uintptr_t)((uint64_t)1ULL);
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t67 + (uintptr_t)((uint64_t)1ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                            gm_l3 = t72;
                        }
gm_lb6:;
                    }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_line_string_52gkeoc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_write_line_string_52gkeoc F;
    void * gm_l0; /* out */
    gm_b16_8 gm_l1; /* text */
    uint64_t gm_l2; /* col */
    gm_b16_8 gm_l3; /* rest */
    uint64_t gm_l4; /* end */
    gm_b16_8 gm_l5; /* line */
    GM_STACK_CHECK(&F, 545u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t8 = gm_l0;
    uint64_t t9 = gm_f_out_column_hr4hgng(t8);
    gm_l2 = t9;
    gm_b16_8 t10 = gm_l1;
    gm_l3 = t10;
    {
        for (;;) {
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t12 = (t11 > ((uint64_t)0ULL));
            if (!t12) {
                goto gm_lb1;
            }
            {
                gm_b16_8 t13 = gm_l3;
                uint64_t t14 = gm_f_line_end_jm825k5(t13, ((uint64_t)0ULL));
                gm_l4 = t14;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t17 = (!(t15 == t16));
                if (t17) {
                    void * t18 = gm_l0;
                    gm_b0_1 t19 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t18, ((uint8_t)10ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t20 = gm_l0;
                    uint64_t t21 = gm_l2;
                    gm_b0_1 t22 = gm_f_push_spaces_732bua4_sso7d0d((void *)NULL, cx, NULL, t20, t21);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t25 = gm_l4;
                uint64_t t26 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t27 = (uintptr_t)t25;
                if (t26 > t27 || t27 > (uintptr_t)t24) gm_trap_slice(t26, t27, t24, gm_srceoep1gquqdsq, 477, 17);
                uint64_t t28 = ((uintptr_t)t25) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t29;
                GM_ST(void *, (uint8_t *)&t29, (void *)(((uint8_t *)t23 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(t28));
                gm_l5 = t29;
                gm_b16_8 t30 = gm_l5;
                gm_b16_8 t31;
                GM_ST(void *, (uint8_t *)&t31, (void *)(gm_s48ashbog6rv5));
                GM_ST(uintptr_t, (uint8_t *)&t31 + 8, (uintptr_t)(1));
                uint8_t t32 = gm_f_ends_with_biriu5l(t30, t31);
                if (t32) {
                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t x38 = t35;
                    uint64_t r36 = (uint64_t)(x38 - ((uint64_t)1ULL)); bool o37 = r36 > x38;
                    if (o37) gm_trap("integer overflow in `-`", gm_srceoep1gquqdsq, 478, 49);
                    uint64_t t39 = r36;
                    uint64_t t40 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t41 = (uintptr_t)t39;
                    if (t40 > t41 || t41 > (uintptr_t)t34) gm_trap_slice(t40, t41, t34, gm_srceoep1gquqdsq, 478, 42);
                    uint64_t t42 = ((uintptr_t)t39) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t43;
                    GM_ST(void *, (uint8_t *)&t43, (void *)(((uint8_t *)t33 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(t42));
                    gm_l5 = t43;
                }
                void * t44 = gm_l0;
                gm_b16_8 t45 = gm_l5;
                gm_b0_1 t46 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t44, t45);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t47 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t49 = gm_l4;
                uint64_t r50; bool o51 = __builtin_add_overflow(t49, ((uint64_t)1ULL), &r50);
                if (o51) gm_trap("integer overflow in `+`", gm_srceoep1gquqdsq, 480, 22);
                uint64_t t52 = r50;
                uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t54 = (t52 < t53 ? t52 : t53);
                uint64_t t55 = (uintptr_t)t54;
                uint64_t t56 = (uintptr_t)t48;
                if (t55 > t56 || t56 > (uintptr_t)t48) gm_trap_slice(t55, t56, t48, gm_srceoep1gquqdsq, 480, 16);
                uint64_t t57 = ((uintptr_t)t48) - (uintptr_t)t54;
                gm_b16_8 t58;
                GM_ST(void *, (uint8_t *)&t58, (void *)(((uint8_t *)t47 + (uintptr_t)t54 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(t57));
                gm_l3 = t58;
                {
                    for (;;) {
                        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t60 = (t59 > ((uint64_t)0ULL));
                        if (!t60) {
                            goto gm_lb4;
                        }
                        void * t61 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 1));
                        gm_tqs5p4n2tq19v t64;
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)32ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t64 + 1), ((uint8_t)9ULL));
                        uint8_t t65 = 0;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 0, ((uint8_t *)&t63))) t65 = 1;
                        if (gm_eqjmccqdb90f(((uint8_t *)&t64) + 1, ((uint8_t *)&t63))) t65 = 1;
                        uint8_t t66 = (uint8_t)(t65);
                        if (!t66) {
                            goto gm_lb4;
                        }
                        {
                            void * t67 = GM_LD(void *, ((uint8_t *)&gm_l3));
                            uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                            uint64_t t69 = (uintptr_t)((uint64_t)1ULL);
                            uint64_t t70 = (uintptr_t)t68;
                            if (t69 > t70 || t70 > (uintptr_t)t68) gm_trap_slice(t69, t70, t68, gm_srceoep1gquqdsq, 481, 64);
                            uint64_t t71 = ((uintptr_t)t68) - (uintptr_t)((uint64_t)1ULL);
                            gm_b16_8 t72;
                            GM_ST(void *, (uint8_t *)&t72, (void *)(((uint8_t *)t67 + (uintptr_t)((uint64_t)1ULL) * 1)));
                            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(t71));
                            gm_l3 = t72;
                        }
gm_lb6:;
                    }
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
