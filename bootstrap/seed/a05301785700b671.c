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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k54eur9p2kj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k65opt6g4vq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kfja0m90lj4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klutsknlgnh_t;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; } gm_t4q2b5ibsrdik;
typedef struct { int64_t f0; uint8_t f1; uint8_t pe[7]; } gm_t913bb735pvt5;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint8_t v1; } f1; } gm_tum2strs1ckr2;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_cskjv6t053tkje) == 16 && _Alignof(gm_cskjv6t053tkje) == 8 && offsetof(gm_cskjv6t053tkje, f0) == 0 && offsetof(gm_cskjv6t053tkje, f1) == 8, "layout of `Char`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tj2m9dbh1ekv6 f0; uint8_t f1; uint8_t pe[3]; } gm_t46lmulm8gaj3;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t4q2b5ibsrdik) == 6 && _Alignof(gm_t4q2b5ibsrdik) == 1 && offsetof(gm_t4q2b5ibsrdik, f0) == 0 && offsetof(gm_t4q2b5ibsrdik, f1) == 1 && offsetof(gm_t4q2b5ibsrdik, f2) == 2 && offsetof(gm_t4q2b5ibsrdik, f3) == 3 && offsetof(gm_t4q2b5ibsrdik, f4) == 4 && offsetof(gm_t4q2b5ibsrdik, f5) == 5, "layout of `OpenOptions`");
typedef struct { gm_tqs5p4n2tq19v f0; gm_tqs5p4n2tq19v f1; } gm_t5r6k0fdcfsb3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t913bb735pvt5) == 16 && _Alignof(gm_t913bb735pvt5) == 8 && offsetof(gm_t913bb735pvt5, f0) == 0 && offsetof(gm_t913bb735pvt5, f1) == 8, "layout of `?i64`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_t2lqu8jsj511d f0; uint8_t f1; uint8_t pe[7]; } gm_tc70a9dbbmgkg;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tj2m9dbh1ekv6 v1; } f1; } gm_tij245bdr7emd;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_tum2strs1ckr2 f0; uint8_t f1; uint8_t pe[3]; } gm_ts06tb4mldv43;
_Static_assert(sizeof(gm_tum2strs1ckr2) == 8 && _Alignof(gm_tum2strs1ckr2) == 4 && offsetof(gm_tum2strs1ckr2, f0) == 0 && offsetof(gm_tum2strs1ckr2, f1) == 4, "layout of `Escape`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_t9qkh0rsooc8d v1; void * v2; void * v3; gm_tibupt4dmcqai v4; gm_b16_8 v5; gm_b16_8 v6; gm_t9qkh0rsooc8d v7; } f1; } gm_t3fcbuehh3bs2;
_Static_assert(sizeof(gm_t46lmulm8gaj3) == 12 && _Alignof(gm_t46lmulm8gaj3) == 4 && offsetof(gm_t46lmulm8gaj3, f0) == 0 && offsetof(gm_t46lmulm8gaj3, f1) == 8, "layout of `?IntSuffix`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t5r6k0fdcfsb3) == 4 && _Alignof(gm_t5r6k0fdcfsb3) == 1 && offsetof(gm_t5r6k0fdcfsb3, f0) == 0 && offsetof(gm_t5r6k0fdcfsb3, f1) == 2, "layout of `(?u8, ?u8)`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tc70a9dbbmgkg) == 24 && _Alignof(gm_tc70a9dbbmgkg) == 8 && offsetof(gm_tc70a9dbbmgkg, f0) == 0 && offsetof(gm_tc70a9dbbmgkg, f1) == 16, "layout of `?(u64, u64)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tij245bdr7emd) == 24 && _Alignof(gm_tij245bdr7emd) == 8 && offsetof(gm_tij245bdr7emd, f0) == 0 && offsetof(gm_tij245bdr7emd, f1) == 8, "layout of `string!IntSuffix`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts06tb4mldv43) == 12 && _Alignof(gm_ts06tb4mldv43) == 4 && offsetof(gm_ts06tb4mldv43, f0) == 0 && offsetof(gm_ts06tb4mldv43, f1) == 8, "layout of `?Escape`");
_Static_assert(sizeof(gm_t3fcbuehh3bs2) == 32 && _Alignof(gm_t3fcbuehh3bs2) == 8 && offsetof(gm_t3fcbuehh3bs2, f0) == 0 && offsetof(gm_t3fcbuehh3bs2, f1) == 8, "layout of `TokenKind`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
typedef struct { gm_tbil905j7kv47 f0; gm_t46lmulm8gaj3 f1; uint8_t f2; uint8_t pe[3]; } gm_t4deu3b7rqgg6;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_t4deu3b7rqgg6) == 64 && _Alignof(gm_t4deu3b7rqgg6) == 8 && offsetof(gm_t4deu3b7rqgg6, f0) == 0 && offsetof(gm_t4deu3b7rqgg6, f1) == 48 && offsetof(gm_t4deu3b7rqgg6, f2) == 60, "layout of `IntLit`");
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { gm_t5sshbe29di0m f0; gm_taari1s0m51a7 f1; uint8_t pe[6]; } gm_ttiv0pq08sptj;
_Static_assert(sizeof(gm_ttiv0pq08sptj) == 104 && _Alignof(gm_ttiv0pq08sptj) == 8 && offsetof(gm_ttiv0pq08sptj, f0) == 0 && offsetof(gm_ttiv0pq08sptj, f1) == 96, "layout of `FloatLit`");
struct gm_fr_add_note_46v502s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_all_digits_e77c2k1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_at_exponent_qp4713f {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_byte_b4v8vul {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_current_char_ctktsl2 {
    gm_frame h;
    gm_tb31k5l794t7p ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_emit_char_1ips8a1 {
    gm_frame h;
    gm_t4deu3b7rqgg6 l3; /* lit */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_error_p5r0d56 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_float_suffix_lh8qbg0 {
    gm_frame h;
    gm_taari1s0m51a7 ret;
};
struct gm_fr_float_value_ip18r0p {
    gm_frame h;
    gm_trqfvmjtt4sij l11; /* digits */
    gm_tbil905j7kv47 l18; /* mantissa */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_format_16f92bp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_1kivsu4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3rm05av {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_51h4888 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_78j0ecp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_b6aggpq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_convcvp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ek7crui {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eue6enu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g6sh9k2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ikusttp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ooibcq2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ufd866t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fraction_follows_ivbj04h {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_int_suffix_j594l00 {
    gm_frame h;
    gm_tij245bdr7emd ret;
};
struct gm_fr_int_value_cnmrbr4 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_is_digit_2hoggnj {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_hex_digit_9lads51 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_lex_char_4qk4vjp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lex_escape_7pnp2v0 {
    gm_frame h;
    gm_ts06tb4mldv43 ret;
};
struct gm_fr_lex_field_index_pf905g6 {
    gm_frame h;
    gm_tbil905j7kv47 l2; /* value */
    gm_b0_1 ret;
};
struct gm_fr_lex_number_9j9sdfi {
    gm_frame h;
    gm_t4gut2c9fj1kt l21; /* d */
    gm_t5sshbe29di0m l23; /* value */
    gm_tbil905j7kv47 l24; /* value */
    gm_b0_1 ret;
};
struct gm_fr_lex_raw_string_uf6bd4g {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* bytes */
    gm_t4gut2c9fj1kt l4; /* d */
    gm_b0_1 ret;
};
struct gm_fr_lex_string_bcdbdjm {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* bytes */
    gm_b0_1 ret;
};
struct gm_fr_lex_unicode_escape_ns81oou {
    gm_frame h;
    gm_ts06tb4mldv43 ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lone_cr_ktb0jvm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_parse_valid_9fjef3j {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_peek_72bostn {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_peek_at_74p8lkq {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_utf8_bjq6ubs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_radix_name_5kts8t0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_scan_digits_jhpsv6j {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_scan_exponent_20o8k8o {
    gm_frame h;
    int64_t ret;
};
struct gm_fr_skip_to_closing_quote_qmb6ii3 {
    gm_frame h;
    uint8_t ret;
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
struct gm_fr_unterminated_at_line_end_v8hbf1f {
    gm_frame h;
    gm_t4gut2c9fj1kt l2; /* d */
    gm_b0_1 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_all_digits_e77c2k1(gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_at_exponent_qp4713f(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint64_t gm_f_backtick_run_l95fb09(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_byte_b4v8vul(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_cskjv6t053tkje gm_f_current_char_ctktsl2(void * a0);
__attribute__((aligned(4))) gm_cskjv6t053tkje gm_f_decode_jrk6b03(gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) uint32_t gm_f_digit_value_8ogbrqp(uint8_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_emit_ekvv703_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint64_t a2, uint64_t a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_p5r0d56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_float_suffix_lh8qbg0(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4);
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4);
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4);
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_eara94q(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_eara94q_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_eara94q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_eara94q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ooibcq2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0);
__attribute__((aligned(4))) uint8_t gm_f_fraction_follows_ivbj04h(void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_digit_2hoggnj(uint8_t a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_hex_digit_9lads51(uint8_t a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lone_cr_ktb0jvm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_j2spmhj(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_j2spmhj_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_j2spmhj_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_j2spmhj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_q1fs5ps(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_q1fs5ps_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_q1fs5ps_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_q1fs5ps_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_parse_fbta82r(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_fbta82r_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_fbta82r_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_fbta82r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_72bostn(void * a0);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_peek_at_74p8lkq(void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_radix_name_5kts8t0(uint32_t a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_scaled_ufcgnm9(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, int64_t a2);
__attribute__((aligned(4))) void gm_f_scaled_ufcgnm9_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, int64_t a2);
__attribute__((aligned(4))) void gm_f_scaled_ufcgnm9_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, int64_t a2);
__attribute__((aligned(4))) void gm_f_scaled_ufcgnm9_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1, int64_t a2);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_scan_ident_h1b2n4u(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) uint8_t gm_f_skip_to_closing_quote_qmb6ii3(void * a0);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_64igq5o(uint32_t a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_span_tg7cev6(void * a0, uint64_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_c644mb9o5bq_t gm_c644mb9o5bq[1] __attribute__((aligned(8)));
extern const gm_k54eur9p2kj_t gm_k54eur9p2kj[1] __attribute__((aligned(8)));
extern const gm_k65opt6g4vq_t gm_k65opt6g4vq[1] __attribute__((aligned(8)));
extern const gm_kfja0m90lj4_t gm_kfja0m90lj4[1] __attribute__((aligned(8)));
extern const gm_klutsknlgnh_t gm_klutsknlgnh[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0i3i86nphpsh[6];
extern const uint8_t gm_s15p9kmrsfogp[2];
extern const uint8_t gm_s32vm0u5vgiu5[18];
extern const uint8_t gm_s4hf5j4eu72mv[66];
extern const uint8_t gm_s50pmptf3idds[2];
extern const uint8_t gm_s5frmv5tebja4[50];
extern const uint8_t gm_s6groq37ram3h[6];
extern const uint8_t gm_s8e72gdumihb1[7];
extern const uint8_t gm_s94a48vj74t8b[74];
extern const uint8_t gm_sae23ckujbpp9[107];
extern const uint8_t gm_safnb563bt6ue[12];
extern const uint8_t gm_sajhc6og5bv8v[59];
extern const uint8_t gm_saoa4m7dh2vl3[55];
extern const uint8_t gm_scfdk5i1nqc6a[30];
extern const uint8_t gm_se0f2jka437t4[2];
extern const uint8_t gm_se4629k8oa1uo[2];
extern const uint8_t gm_sebojpbfjfgaf[3];
extern const uint8_t gm_seojbs1tqr33k[46];
extern const uint8_t gm_sepo1h9bofnod[30];
extern const uint8_t gm_sf50oc24o4dhk[11];
extern const uint8_t gm_sfd839bbgsa7s[63];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sg550i4fp569j[55];
extern const uint8_t gm_sh6hkhojsmti9[48];
extern const uint8_t gm_sh74p5jjd1e00[4];
extern const uint8_t gm_shnig5tqtdedi[4];
extern const uint8_t gm_sil0do0eri7f7[44];
extern const uint8_t gm_sjblck9bpb6r8[28];
extern const uint8_t gm_sjc9ao9066c7n[33];
extern const uint8_t gm_sjpml17j24nb4[64];
extern const uint8_t gm_skmai4uvseje8[24];
extern const uint8_t gm_skme3gpq5egsp[40];
extern const uint8_t gm_skmueji31ds5r[49];
extern const uint8_t gm_sm9e81djuncnu[4];
extern const uint8_t gm_smit2phoauonm[61];
extern const uint8_t gm_sovc43d45he5a[21];
extern const uint8_t gm_sq9ngpqr0m7ek[31];
extern const uint8_t gm_sqhghq789nvm0[8];
extern const uint8_t gm_sqj9769nr8pm0[48];
extern const uint8_t gm_sqqajgod2bb4o[4];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srct4c97p4hek1p[];
extern const char gm_srcv1nri2247d2r[];
extern const char gm_srcvmmksi0829pa[];
extern const uint8_t gm_srnee0q49ttns[32];
extern const uint8_t gm_ss8q42tvppqf5[79];
extern const uint8_t gm_sscmtmpbttmhb[93];
extern const uint8_t gm_su2flp9mbv542[38];
extern const uint8_t gm_su30pqbigkn5m[6];
extern const uint8_t gm_su7ft5rc766n4[3];
extern const gm_tmpl gm_tpl5gt902348obb;
extern const gm_tmpl gm_tpl6nq0lpkkblpc;
extern const gm_tmpl gm_tpl941gb7vu8kgv;
extern const gm_tmpl gm_tplbcublle8ivup;
extern const gm_tmpl gm_tpli3i5m2srtl1a;
extern const gm_tmpl gm_tplj7j0vuugbh2u;
extern const gm_tmpl gm_tplk6g6bjh5rkat;
extern const gm_tmpl gm_tpll6pilv9krmhr;
extern const gm_tmpl gm_tplm61d8mlvmepm;
extern const gm_tmpl gm_tplopnhfma5is23;
extern const gm_tmpl gm_tplqjo10upi8bs6;
extern const gm_tmpl gm_tplrcmh11f2ocju;
extern const gm_tmpl gm_tpls85ptecv5rkj;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_s3ehn79((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_note_46v502s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_add_note_46v502s F;
    void * gm_l0; /* d */
    gm_b16_8 gm_l1; /* note */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 80);
    gm_b16_8 t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_gkki4kq F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* needle */
    GM_STACK_CHECK_SHALLOW(&F, 101u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    gm_b16_8 t5 = gm_l0;
    gm_b16_8 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7 = gm_f_find_nab29co(t5, t6);
    gm_l3 = t7;
    {
        {
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
            if (t8) {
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
        gm_trap("no match arm matched the scrutinee", gm_src3d0v42kavhv7, 113, 50);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_16f92bp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skme3gpq5egsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbcublle8ivup), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_16f92bp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skme3gpq5egsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbcublle8ivup), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_16f92bp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skme3gpq5egsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbcublle8ivup), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_16f92bp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_16f92bp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skme3gpq5egsp));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplbcublle8ivup), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1kivsu4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss8q42tvppqf5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm61d8mlvmepm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1kivsu4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss8q42tvppqf5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm61d8mlvmepm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1kivsu4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss8q42tvppqf5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm61d8mlvmepm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1kivsu4_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_1kivsu4 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ss8q42tvppqf5));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(78));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplm61d8mlvmepm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3rm05av F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sscmtmpbttmhb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(92));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll6pilv9krmhr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3rm05av F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sscmtmpbttmhb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(92));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll6pilv9krmhr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3rm05av F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sscmtmpbttmhb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(92));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll6pilv9krmhr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3rm05av_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_3rm05av F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sscmtmpbttmhb));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(92));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpll6pilv9krmhr), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_51h4888 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjc9ao9066c7n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplj7j0vuugbh2u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_51h4888 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjc9ao9066c7n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s3ehn79((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplj7j0vuugbh2u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_51h4888 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjc9ao9066c7n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplj7j0vuugbh2u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_51h4888_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_51h4888 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjc9ao9066c7n));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplj7j0vuugbh2u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_78j0ecp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh74p5jjd1e00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls85ptecv5rkj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_78j0ecp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh74p5jjd1e00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls85ptecv5rkj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_78j0ecp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh74p5jjd1e00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls85ptecv5rkj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_78j0ecp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_78j0ecp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sh74p5jjd1e00));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpls85ptecv5rkj), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_b6aggpq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sepo1h9bofnod));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplopnhfma5is23), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_b6aggpq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sepo1h9bofnod));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s3ehn79((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplopnhfma5is23), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_b6aggpq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sepo1h9bofnod));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplopnhfma5is23), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_b6aggpq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_b6aggpq F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sepo1h9bofnod));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplopnhfma5is23), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_convcvp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjpml17j24nb4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6nq0lpkkblpc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_convcvp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjpml17j24nb4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6nq0lpkkblpc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_convcvp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjpml17j24nb4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6nq0lpkkblpc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_convcvp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_convcvp F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sjpml17j24nb4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(63));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl6nq0lpkkblpc), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ek7crui F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_su2flp9mbv542));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl941gb7vu8kgv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui_s3ehn79(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ek7crui F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_su2flp9mbv542));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s3ehn79((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl941gb7vu8kgv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui_s8bq5vr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ek7crui F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_su2flp9mbv542));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl941gb7vu8kgv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ek7crui_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ek7crui F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_su2flp9mbv542));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(37));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl941gb7vu8kgv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eue6enu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scfdk5i1nqc6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli3i5m2srtl1a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eue6enu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scfdk5i1nqc6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli3i5m2srtl1a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eue6enu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scfdk5i1nqc6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli3i5m2srtl1a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eue6enu_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eue6enu F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_scfdk5i1nqc6a));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(29));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpli3i5m2srtl1a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g6sh9k2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seojbs1tqr33k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5gt902348obb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g6sh9k2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seojbs1tqr33k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_roumpdn_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5gt902348obb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g6sh9k2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seojbs1tqr33k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_roumpdn_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5gt902348obb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g6sh9k2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g6sh9k2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_seojbs1tqr33k));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5gt902348obb), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_ikusttp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skmueji31ds5r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(48));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrcmh11f2ocju), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_ikusttp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skmueji31ds5r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(48));
    gm_b16_8 t4 = gm_f_format_lo2svpj_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrcmh11f2ocju), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_ikusttp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skmueji31ds5r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(48));
    gm_b16_8 t4 = gm_f_format_lo2svpj_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrcmh11f2ocju), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ikusttp_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_ikusttp F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_skmueji31ds5r));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(48));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrcmh11f2ocju), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_ufd866t F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s94a48vj74t8b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_eara94q((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqjo10upi8bs6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t_s3ehn79(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_ufd866t F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s94a48vj74t8b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_eara94q_s3ehn79((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqjo10upi8bs6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_ufd866t F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s94a48vj74t8b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_eara94q_s8bq5vr((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqjo10upi8bs6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ufd866t_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a0) {
    struct gm_fr_format_ufd866t F;
    gm_tm98ap4112hee gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tm98ap4112hee t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s94a48vj74t8b));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(73));
    gm_b16_8 t4 = gm_f_format_eara94q_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqjo10upi8bs6), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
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
            gm_f_new_20tfatq_s3ehn79((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_s3ehn79((void *)NULL, cx, NULL, t5, t6);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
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
            gm_f_new_20tfatq_s8bq5vr((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_s8bq5vr((void *)NULL, cx, NULL, t5, t6);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_s3ehn79((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_6b0rbab F;
    uint64_t gm_l0; /* x */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    unsigned __int128 t3 = (unsigned __int128)t2;
    gm_f_from_u128_pgnduj3_s8bq5vr((void *)&(*(gm_tbci5ospk5nnn *)gm_out), (void *)NULL, cx, NULL, t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab_s3ehn79((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab_s8bq5vr((void *)&t3, (void *)NULL, cx, NULL, t2);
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
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2) {
    struct gm_fr_int_value_cnmrbr4 F;
    void * gm_l0; /* lx */
    gm_t2lqu8jsj511d gm_l1; /* digits */
    uint32_t gm_l2; /* radix */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t7 = (uintptr_t)t5;
    uint64_t t8 = (uintptr_t)t6;
    if (t7 > t8 || t8 > (uintptr_t)t4) gm_trap_slice(t7, t8, t4, gm_srct4c97p4hek1p, 216, 17);
    uint64_t t9 = ((uintptr_t)t6) - (uintptr_t)t5;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(((uint8_t *)t3 + (uintptr_t)t5 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(t9));
    uint32_t t11 = gm_l2;
    gm_f_parse_valid_9fjef3j((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10, t11);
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
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2) {
    struct gm_fr_int_value_cnmrbr4 F;
    void * gm_l0; /* lx */
    gm_t2lqu8jsj511d gm_l1; /* digits */
    uint32_t gm_l2; /* radix */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t7 = (uintptr_t)t5;
    uint64_t t8 = (uintptr_t)t6;
    if (t7 > t8 || t8 > (uintptr_t)t4) gm_trap_slice(t7, t8, t4, gm_srct4c97p4hek1p, 216, 17);
    uint64_t t9 = ((uintptr_t)t6) - (uintptr_t)t5;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(((uint8_t *)t3 + (uintptr_t)t5 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(t9));
    uint32_t t11 = gm_l2;
    gm_f_parse_valid_9fjef3j_s3ehn79((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10, t11);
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
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2) {
    struct gm_fr_int_value_cnmrbr4 F;
    void * gm_l0; /* lx */
    gm_t2lqu8jsj511d gm_l1; /* digits */
    uint32_t gm_l2; /* radix */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t7 = (uintptr_t)t5;
    uint64_t t8 = (uintptr_t)t6;
    if (t7 > t8 || t8 > (uintptr_t)t4) gm_trap_slice(t7, t8, t4, gm_srct4c97p4hek1p, 216, 17);
    uint64_t t9 = ((uintptr_t)t6) - (uintptr_t)t5;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(((uint8_t *)t3 + (uintptr_t)t5 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(t9));
    uint32_t t11 = gm_l2;
    gm_f_parse_valid_9fjef3j_s8bq5vr((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10, t11);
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
inline __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2) {
    struct gm_fr_int_value_cnmrbr4 F;
    void * gm_l0; /* lx */
    gm_t2lqu8jsj511d gm_l1; /* digits */
    uint32_t gm_l2; /* radix */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 8));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 8) + 8));
    uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l1));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint64_t t7 = (uintptr_t)t5;
    uint64_t t8 = (uintptr_t)t6;
    if (t7 > t8 || t8 > (uintptr_t)t4) gm_trap_slice(t7, t8, t4, gm_srct4c97p4hek1p, 216, 17);
    uint64_t t9 = ((uintptr_t)t6) - (uintptr_t)t5;
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(((uint8_t *)t3 + (uintptr_t)t5 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(t9));
    uint32_t t11 = gm_l2;
    gm_f_parse_valid_9fjef3j_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10, t11);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_hex_digit_9lads51(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_hex_digit_9lads51 F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 21u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t t2 = gm_l0;
    uint8_t t3 = gm_f_is_digit_2hoggnj(t2);
    if (t3) {
        gm_l2 = ((uint8_t)1);
    } else {
        uint8_t t4 = gm_l0;
        uint8_t t5 = (t4 >= ((uint8_t)97ULL));
        if (t5) {
            uint8_t t6 = gm_l0;
            uint8_t t7 = (t6 <= ((uint8_t)102ULL));
            gm_l3 = t7;
        } else {
            gm_l3 = ((uint8_t)0);
        }
        uint8_t t8 = gm_l3;
        gm_l2 = t8;
    }
    uint8_t t9 = gm_l2;
    if (t9) {
        gm_l1 = ((uint8_t)1);
    } else {
        uint8_t t10 = gm_l0;
        uint8_t t11 = (t10 >= ((uint8_t)65ULL));
        if (t11) {
            uint8_t t12 = gm_l0;
            uint8_t t13 = (t12 <= ((uint8_t)70ULL));
            gm_l4 = t13;
        } else {
            gm_l4 = ((uint8_t)0);
        }
        uint8_t t14 = gm_l4;
        gm_l1 = t14;
    }
    uint8_t t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_kl0t9m0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_84b0b46();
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_new_20tfatq F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t11 = gm_f_regrow_0jmnnpk_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)16ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) uint8_t gm_f_all_digits_e77c2k1(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_all_digits_e77c2k1 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t7 = gm_l0;
    gm_l1 = t7;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l2;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t13 = gm_l2;
                {
                    {
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)t11) + (uintptr_t)t13 * 1));
                        gm_l3 = t14;
                        uint8_t t15 = gm_l3;
                        uint8_t t16 = gm_f_is_digit_2hoggnj(t15);
                        uint8_t t17 = (uint8_t)!t16;
                        if (t17) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 504, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l2;
            uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t19;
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
inline __attribute__((aligned(4))) uint8_t gm_f_at_exponent_qp4713f(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_at_exponent_qp4713f F;
    void * gm_l0; /* lx */
    gm_b16_8 gm_l1; /* markers */
    uint8_t gm_l2; /* m */
    uint64_t gm_l3; /* i */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tqs5p4n2tq19v gm_l5;
    gm_tqs5p4n2tq19v gm_l6;
    void * t2 = gm_l0;
    gm_tqs5p4n2tq19v t3 = gm_f_peek_72bostn(t2);
    gm_l5 = t3;
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l5))[1] != 0);
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l5));
        gm_l2 = t5;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint8_t t6 = gm_l2;
    gm_b16_8 t7 = gm_l1;
    uint8_t t8 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t7) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t7))) + i * 1, ((uint8_t *)&t6))) { t8 = 1; break; }
    uint8_t t9 = (uint8_t)(!t8);
    if (t9) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_l3 = ((uint64_t)1ULL);
    void * t10 = gm_l0;
    uint64_t t11 = gm_l3;
    gm_tqs5p4n2tq19v t12 = gm_f_peek_at_74p8lkq(t10, t11);
    gm_tqs5p4n2tq19v t13;
    GM_ST(uint8_t, ((uint8_t *)&t13), ((uint8_t)43ULL));
    ((uint8_t *)&t13)[1] = 1;
    gm_tqs5p4n2tq19v t14;
    GM_ST(uint8_t, ((uint8_t *)&t14), ((uint8_t)45ULL));
    ((uint8_t *)&t14)[1] = 1;
    gm_t5r6k0fdcfsb3 t15;
    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t15 + 0), t13);
    GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t15 + 2), t14);
    uint8_t t16 = 0;
    if (gm_eqb44cb3cf1n(((uint8_t *)&t15) + 0, ((uint8_t *)&t12))) t16 = 1;
    if (gm_eqb44cb3cf1n(((uint8_t *)&t15) + 2, ((uint8_t *)&t12))) t16 = 1;
    uint8_t t17 = (uint8_t)(t16);
    if (t17) {
        uint64_t t18 = gm_l3;
        uint64_t r19; bool o20 = __builtin_add_overflow(t18, ((uint64_t)1ULL), &r19);
        if (o20) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 182, 38);
        uint64_t t21 = r19;
        gm_l3 = t21;
    }
    void * t22 = gm_l0;
    uint64_t t23 = gm_l3;
    gm_tqs5p4n2tq19v t24 = gm_f_peek_at_74p8lkq(t22, t23);
    gm_l6 = t24;
    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
    if (t25) {
        uint8_t t26 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
        gm_l4 = t26;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint8_t t27 = gm_l4;
    uint8_t t28 = gm_f_is_digit_2hoggnj(t27);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_emit_char_1ips8a1 F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* value */
    uint64_t gm_l2; /* lo */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l1;
        uint64_t t3 = (uint64_t)t2;
        gm_tbil905j7kv47 t4;
        gm_f_from_u64_ud13q5v((void *)&t4, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t46lmulm8gaj3 t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, (uint8_t *)&F.l3 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l3 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&F.l3 + 0), t4);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&F.l3 + 48), t5);
        GM_ST(uint8_t, ((uint8_t *)&F.l3 + 60), ((uint8_t)1));
    }
    {
        void * t6 = gm_l0;
        void * t7 = gm_f_new_q1fs5ps((void *)NULL, cx, NULL, &(*(gm_t4deu3b7rqgg6 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k54eur9p2kj)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t8 = gm_l2;
        void * t9 = gm_l0;
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
        gm_t3fcbuehh3bs2 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t11 + 8), t7);
        gm_b0_1 t12 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t6, &t11, t8, t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_emit_char_1ips8a1 F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* value */
    uint64_t gm_l2; /* lo */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l1;
        uint64_t t3 = (uint64_t)t2;
        gm_tbil905j7kv47 t4;
        gm_f_from_u64_ud13q5v_s3ehn79((void *)&t4, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t46lmulm8gaj3 t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, (uint8_t *)&F.l3 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l3 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&F.l3 + 0), t4);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&F.l3 + 48), t5);
        GM_ST(uint8_t, ((uint8_t *)&F.l3 + 60), ((uint8_t)1));
    }
    {
        void * t6 = gm_l0;
        void * t7 = gm_f_new_q1fs5ps_s3ehn79((void *)NULL, cx, NULL, &(*(gm_t4deu3b7rqgg6 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k54eur9p2kj)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t8 = gm_l2;
        void * t9 = gm_l0;
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
        gm_t3fcbuehh3bs2 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t11 + 8), t7);
        gm_b0_1 t12 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t6, &t11, t8, t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_emit_char_1ips8a1 F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* value */
    uint64_t gm_l2; /* lo */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l1;
        uint64_t t3 = (uint64_t)t2;
        gm_tbil905j7kv47 t4;
        gm_f_from_u64_ud13q5v_s8bq5vr((void *)&t4, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t46lmulm8gaj3 t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, (uint8_t *)&F.l3 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l3 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&F.l3 + 0), t4);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&F.l3 + 48), t5);
        GM_ST(uint8_t, ((uint8_t *)&F.l3 + 60), ((uint8_t)1));
    }
    {
        void * t6 = gm_l0;
        void * t7 = gm_f_new_q1fs5ps_s8bq5vr((void *)NULL, cx, NULL, &(*(gm_t4deu3b7rqgg6 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k54eur9p2kj)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t8 = gm_l2;
        void * t9 = gm_l0;
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
        gm_t3fcbuehh3bs2 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t11 + 8), t7);
        gm_b0_1 t12 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t6, &t11, t8, t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_char_1ips8a1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_emit_char_1ips8a1 F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* value */
    uint64_t gm_l2; /* lo */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        uint32_t t2 = gm_l1;
        uint64_t t3 = (uint64_t)t2;
        gm_tbil905j7kv47 t4;
        gm_f_from_u64_ud13q5v_sso7d0d((void *)&t4, (void *)NULL, cx, NULL, t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t46lmulm8gaj3 t5;
        memset(&t5, 0, sizeof t5);
        GM_ST(uint8_t, (uint8_t *)&F.l3 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&F.l3 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&F.l3 + 0), t4);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&F.l3 + 48), t5);
        GM_ST(uint8_t, ((uint8_t *)&F.l3 + 60), ((uint8_t)1));
    }
    {
        void * t6 = gm_l0;
        void * t7 = gm_f_new_q1fs5ps_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t4deu3b7rqgg6 *)((uint8_t *)&F.l3)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k54eur9p2kj)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t8 = gm_l2;
        void * t9 = gm_l0;
        uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
        gm_t3fcbuehh3bs2 t11;
        GM_ST(uint8_t, (uint8_t *)&t11 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t11 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t11 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t11 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t11 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t11 + 8), t7);
        gm_b0_1 t12 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t6, &t11, t8, t10);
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
inline __attribute__((aligned(4))) gm_taari1s0m51a7 gm_f_float_suffix_lh8qbg0(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_float_suffix_lh8qbg0 F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 134u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_taari1s0m51a7 gm_l1;
    {
        {
            gm_b16_8 t7 = gm_l0;
            gm_b16_8 t8;
            GM_ST(void *, (uint8_t *)&t8, (void *)(gm_shnig5tqtdedi));
            GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(3));
            uint8_t t9 = (gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
            if (!t9) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t10;
            GM_ST(uint8_t, ((uint8_t *)&t10 + 0), ((uint8_t)0ULL));
            gm_taari1s0m51a7 t11;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t11), t10);
            ((uint8_t *)&t11)[1] = 1;
            gm_l1 = t11;
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_b16_8 t12 = gm_l0;
            gm_b16_8 t13;
            GM_ST(void *, (uint8_t *)&t13, (void *)(gm_sm9e81djuncnu));
            GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(3));
            uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
            if (!t14) {
                goto gm_lb3;
            }
            gm_t9qkh0rsooc8d t15;
            GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)1ULL));
            gm_taari1s0m51a7 t16;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[1] = 1;
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_b16_8 t17 = gm_l0;
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sqqajgod2bb4o));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(3));
            uint8_t t19 = (gm_eq0iqiubfm7e(((uint8_t *)&t17), ((uint8_t *)&t18)));
            if (!t19) {
                goto gm_lb4;
            }
            gm_t9qkh0rsooc8d t20;
            GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)2ULL));
            gm_taari1s0m51a7 t21;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t21), t20);
            ((uint8_t *)&t21)[1] = 1;
            gm_l1 = t21;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_taari1s0m51a7 t22;
            memset(&t22, 0, sizeof t22);
            gm_l1 = t22;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 534, 50);
    }
gm_lb1:;
    gm_taari1s0m51a7 t23 = gm_l1;
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4) {
    struct gm_fr_float_value_ip18r0p F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    gm_t2lqu8jsj511d gm_l2; /* int_part */
    gm_tc70a9dbbmgkg gm_l3; /* frac_part */
    int64_t gm_l4; /* exp */
    gm_t2lqu8jsj511d gm_l5; /* frac */
    gm_b16_8 gm_l6; /* frac_text */
    int64_t gm_l7; /* frac_digits */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint8_t gm_l10; /* c */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l14; /* c */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint8_t gm_l17; /* c */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t17) {
        gm_t2lqu8jsj511d t18 = GM_LD(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l3));
        gm_l5 = t18;
    } else {
        gm_t2lqu8jsj511d t19;
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t19 + 8), ((uint64_t)0ULL));
        gm_l5 = t19;
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 8));
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
    uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t25 = (uintptr_t)t23;
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t22) gm_trap_slice(t25, t26, t22, gm_srct4c97p4hek1p, 227, 18);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)t23;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t21 + (uintptr_t)t23 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    gm_l6 = t28;
    gm_l7 = ((int64_t)0LL);
    gm_b16_8 t29 = gm_l6;
    gm_l8 = t29;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l9;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t35 = gm_l9;
                {
                    {
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                        gm_l10 = t36;
                        uint8_t t37 = gm_l10;
                        uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                        if (t38) {
                            int64_t t39 = gm_l7;
                            int64_t r40; bool o41 = __builtin_add_overflow(t39, ((int64_t)1LL), &r40);
                            if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 230, 27);
                            int64_t t42 = r40;
                            gm_l7 = t42;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 229, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l9;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t44;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_uvfu1k1((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t45;
    }
    void * t46 = gm_l0;
    void * t47 = GM_LD(void *, (((uint8_t *)t46) + 8));
    uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 8) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t51 = (uintptr_t)t49;
    uint64_t t52 = (uintptr_t)t50;
    if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srct4c97p4hek1p, 233, 14);
    uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
    gm_l12 = t54;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t55 = gm_l13;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb6;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t60 = gm_l13;
                {
                    {
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                        gm_l14 = t61;
                        uint8_t t62 = gm_l14;
                        uint8_t t63 = (!(t62 == ((uint8_t)95ULL)));
                        if (t63) {
                            void * t64 = (void *)((uint8_t *)&F.l11);
                            uint8_t t65 = gm_l14;
                            gm_b0_1 t66 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 233, 5);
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
    gm_b16_8 t69 = gm_l6;
    gm_l15 = t69;
    gm_l16 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t70 = gm_l16;
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            uint8_t t72 = (t70 < t71);
            if (!t72) {
                goto gm_lb11;
            }
            {
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l15));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint64_t t75 = gm_l16;
                {
                    {
                        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t75 * 1));
                        gm_l17 = t76;
                        uint8_t t77 = gm_l17;
                        uint8_t t78 = (!(t77 == ((uint8_t)95ULL)));
                        if (t78) {
                            void * t79 = (void *)((uint8_t *)&F.l11);
                            uint8_t t80 = gm_l17;
                            gm_b0_1 t81 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 236, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t82 = gm_l16;
            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t83;
        }
    }
gm_lb11:;
    {
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
        uint32_t t86 = gm_l1;
        gm_f_parse_valid_9fjef3j((void *)&F.l18, (void *)NULL, cx, NULL, t85, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t87 = gm_l1;
    uint8_t t88 = ((t87 == ((uint32_t)16ULL)));
    if (t88) {
        int64_t t89 = gm_l4;
        int64_t t90 = gm_l7;
        int64_t r91; bool o92 = __builtin_mul_overflow(((int64_t)4LL), t90, &r91);
        if (o92) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 241, 61);
        int64_t t93 = r91;
        int64_t r94; bool o95 = __builtin_sub_overflow(t89, t93, &r94);
        if (o95) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 241, 55);
        int64_t t96 = r94;
        gm_tbil905j7kv47 t97 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t97, ((uint32_t)2ULL), t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        int64_t t98 = gm_l4;
        int64_t t99 = gm_l7;
        int64_t r100; bool o101 = __builtin_sub_overflow(t98, t99, &r100);
        if (o101) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 242, 32);
        int64_t t102 = r100;
        gm_tbil905j7kv47 t103 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t103, ((uint32_t)10ULL), t102);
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
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4) {
    struct gm_fr_float_value_ip18r0p F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    gm_t2lqu8jsj511d gm_l2; /* int_part */
    gm_tc70a9dbbmgkg gm_l3; /* frac_part */
    int64_t gm_l4; /* exp */
    gm_t2lqu8jsj511d gm_l5; /* frac */
    gm_b16_8 gm_l6; /* frac_text */
    int64_t gm_l7; /* frac_digits */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint8_t gm_l10; /* c */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l14; /* c */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint8_t gm_l17; /* c */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t17) {
        gm_t2lqu8jsj511d t18 = GM_LD(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l3));
        gm_l5 = t18;
    } else {
        gm_t2lqu8jsj511d t19;
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t19 + 8), ((uint64_t)0ULL));
        gm_l5 = t19;
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 8));
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
    uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t25 = (uintptr_t)t23;
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t22) gm_trap_slice(t25, t26, t22, gm_srct4c97p4hek1p, 227, 18);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)t23;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t21 + (uintptr_t)t23 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    gm_l6 = t28;
    gm_l7 = ((int64_t)0LL);
    gm_b16_8 t29 = gm_l6;
    gm_l8 = t29;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l9;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t35 = gm_l9;
                {
                    {
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                        gm_l10 = t36;
                        uint8_t t37 = gm_l10;
                        uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                        if (t38) {
                            int64_t t39 = gm_l7;
                            int64_t r40; bool o41 = __builtin_add_overflow(t39, ((int64_t)1LL), &r40);
                            if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 230, 27);
                            int64_t t42 = r40;
                            gm_l7 = t42;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 229, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l9;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t44;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_uvfu1k1_s3ehn79((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t45;
    }
    void * t46 = gm_l0;
    void * t47 = GM_LD(void *, (((uint8_t *)t46) + 8));
    uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 8) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t51 = (uintptr_t)t49;
    uint64_t t52 = (uintptr_t)t50;
    if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srct4c97p4hek1p, 233, 14);
    uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
    gm_l12 = t54;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t55 = gm_l13;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb6;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t60 = gm_l13;
                {
                    {
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                        gm_l14 = t61;
                        uint8_t t62 = gm_l14;
                        uint8_t t63 = (!(t62 == ((uint8_t)95ULL)));
                        if (t63) {
                            void * t64 = (void *)((uint8_t *)&F.l11);
                            uint8_t t65 = gm_l14;
                            gm_b0_1 t66 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 233, 5);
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
    gm_b16_8 t69 = gm_l6;
    gm_l15 = t69;
    gm_l16 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t70 = gm_l16;
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            uint8_t t72 = (t70 < t71);
            if (!t72) {
                goto gm_lb11;
            }
            {
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l15));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint64_t t75 = gm_l16;
                {
                    {
                        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t75 * 1));
                        gm_l17 = t76;
                        uint8_t t77 = gm_l17;
                        uint8_t t78 = (!(t77 == ((uint8_t)95ULL)));
                        if (t78) {
                            void * t79 = (void *)((uint8_t *)&F.l11);
                            uint8_t t80 = gm_l17;
                            gm_b0_1 t81 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 236, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t82 = gm_l16;
            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t83;
        }
    }
gm_lb11:;
    {
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
        uint32_t t86 = gm_l1;
        gm_f_parse_valid_9fjef3j_s3ehn79((void *)&F.l18, (void *)NULL, cx, NULL, t85, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t87 = gm_l1;
    uint8_t t88 = ((t87 == ((uint32_t)16ULL)));
    if (t88) {
        int64_t t89 = gm_l4;
        int64_t t90 = gm_l7;
        int64_t r91; bool o92 = __builtin_mul_overflow(((int64_t)4LL), t90, &r91);
        if (o92) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 241, 61);
        int64_t t93 = r91;
        int64_t r94; bool o95 = __builtin_sub_overflow(t89, t93, &r94);
        if (o95) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 241, 55);
        int64_t t96 = r94;
        gm_tbil905j7kv47 t97 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9_s3ehn79((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t97, ((uint32_t)2ULL), t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        int64_t t98 = gm_l4;
        int64_t t99 = gm_l7;
        int64_t r100; bool o101 = __builtin_sub_overflow(t98, t99, &r100);
        if (o101) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 242, 32);
        int64_t t102 = r100;
        gm_tbil905j7kv47 t103 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9_s3ehn79((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t103, ((uint32_t)10ULL), t102);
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
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4) {
    struct gm_fr_float_value_ip18r0p F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    gm_t2lqu8jsj511d gm_l2; /* int_part */
    gm_tc70a9dbbmgkg gm_l3; /* frac_part */
    int64_t gm_l4; /* exp */
    gm_t2lqu8jsj511d gm_l5; /* frac */
    gm_b16_8 gm_l6; /* frac_text */
    int64_t gm_l7; /* frac_digits */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint8_t gm_l10; /* c */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l14; /* c */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint8_t gm_l17; /* c */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t17) {
        gm_t2lqu8jsj511d t18 = GM_LD(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l3));
        gm_l5 = t18;
    } else {
        gm_t2lqu8jsj511d t19;
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t19 + 8), ((uint64_t)0ULL));
        gm_l5 = t19;
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 8));
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
    uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t25 = (uintptr_t)t23;
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t22) gm_trap_slice(t25, t26, t22, gm_srct4c97p4hek1p, 227, 18);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)t23;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t21 + (uintptr_t)t23 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    gm_l6 = t28;
    gm_l7 = ((int64_t)0LL);
    gm_b16_8 t29 = gm_l6;
    gm_l8 = t29;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l9;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t35 = gm_l9;
                {
                    {
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                        gm_l10 = t36;
                        uint8_t t37 = gm_l10;
                        uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                        if (t38) {
                            int64_t t39 = gm_l7;
                            int64_t r40; bool o41 = __builtin_add_overflow(t39, ((int64_t)1LL), &r40);
                            if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 230, 27);
                            int64_t t42 = r40;
                            gm_l7 = t42;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 229, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l9;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t44;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_uvfu1k1_s8bq5vr((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t45;
    }
    void * t46 = gm_l0;
    void * t47 = GM_LD(void *, (((uint8_t *)t46) + 8));
    uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 8) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t51 = (uintptr_t)t49;
    uint64_t t52 = (uintptr_t)t50;
    if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srct4c97p4hek1p, 233, 14);
    uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
    gm_l12 = t54;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t55 = gm_l13;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb6;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t60 = gm_l13;
                {
                    {
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                        gm_l14 = t61;
                        uint8_t t62 = gm_l14;
                        uint8_t t63 = (!(t62 == ((uint8_t)95ULL)));
                        if (t63) {
                            void * t64 = (void *)((uint8_t *)&F.l11);
                            uint8_t t65 = gm_l14;
                            gm_b0_1 t66 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 233, 5);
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
    gm_b16_8 t69 = gm_l6;
    gm_l15 = t69;
    gm_l16 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t70 = gm_l16;
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            uint8_t t72 = (t70 < t71);
            if (!t72) {
                goto gm_lb11;
            }
            {
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l15));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint64_t t75 = gm_l16;
                {
                    {
                        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t75 * 1));
                        gm_l17 = t76;
                        uint8_t t77 = gm_l17;
                        uint8_t t78 = (!(t77 == ((uint8_t)95ULL)));
                        if (t78) {
                            void * t79 = (void *)((uint8_t *)&F.l11);
                            uint8_t t80 = gm_l17;
                            gm_b0_1 t81 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 236, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t82 = gm_l16;
            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t83;
        }
    }
gm_lb11:;
    {
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
        uint32_t t86 = gm_l1;
        gm_f_parse_valid_9fjef3j_s8bq5vr((void *)&F.l18, (void *)NULL, cx, NULL, t85, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t87 = gm_l1;
    uint8_t t88 = ((t87 == ((uint32_t)16ULL)));
    if (t88) {
        int64_t t89 = gm_l4;
        int64_t t90 = gm_l7;
        int64_t r91; bool o92 = __builtin_mul_overflow(((int64_t)4LL), t90, &r91);
        if (o92) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 241, 61);
        int64_t t93 = r91;
        int64_t r94; bool o95 = __builtin_sub_overflow(t89, t93, &r94);
        if (o95) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 241, 55);
        int64_t t96 = r94;
        gm_tbil905j7kv47 t97 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9_s8bq5vr((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t97, ((uint32_t)2ULL), t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        int64_t t98 = gm_l4;
        int64_t t99 = gm_l7;
        int64_t r100; bool o101 = __builtin_sub_overflow(t98, t99, &r100);
        if (o101) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 242, 32);
        int64_t t102 = r100;
        gm_tbil905j7kv47 t103 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9_s8bq5vr((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t103, ((uint32_t)10ULL), t102);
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
__attribute__((aligned(4))) void gm_f_float_value_ip18r0p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t2lqu8jsj511d a2, const void * a3, int64_t a4) {
    struct gm_fr_float_value_ip18r0p F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    gm_t2lqu8jsj511d gm_l2; /* int_part */
    gm_tc70a9dbbmgkg gm_l3; /* frac_part */
    int64_t gm_l4; /* exp */
    gm_t2lqu8jsj511d gm_l5; /* frac */
    gm_b16_8 gm_l6; /* frac_text */
    int64_t gm_l7; /* frac_digits */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    uint8_t gm_l10; /* c */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l14; /* c */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    uint8_t gm_l17; /* c */
    GM_STACK_CHECK(&F, 847u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    uint8_t t17 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t17) {
        gm_t2lqu8jsj511d t18 = GM_LD(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l3));
        gm_l5 = t18;
    } else {
        gm_t2lqu8jsj511d t19;
        GM_ST(uint64_t, ((uint8_t *)&t19 + 0), ((uint64_t)0ULL));
        GM_ST(uint64_t, ((uint8_t *)&t19 + 8), ((uint64_t)0ULL));
        gm_l5 = t19;
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, (((uint8_t *)t20) + 8));
    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 8) + 8));
    uint64_t t23 = GM_LD(uint64_t, ((uint8_t *)&gm_l5));
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint64_t t25 = (uintptr_t)t23;
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t22) gm_trap_slice(t25, t26, t22, gm_srct4c97p4hek1p, 227, 18);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)t23;
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t21 + (uintptr_t)t23 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    gm_l6 = t28;
    gm_l7 = ((int64_t)0LL);
    gm_b16_8 t29 = gm_l6;
    gm_l8 = t29;
    gm_l9 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l9;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l8));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                uint64_t t35 = gm_l9;
                {
                    {
                        uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)t33) + (uintptr_t)t35 * 1));
                        gm_l10 = t36;
                        uint8_t t37 = gm_l10;
                        uint8_t t38 = (!(t37 == ((uint8_t)95ULL)));
                        if (t38) {
                            int64_t t39 = gm_l7;
                            int64_t r40; bool o41 = __builtin_add_overflow(t39, ((int64_t)1LL), &r40);
                            if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 230, 27);
                            int64_t t42 = r40;
                            gm_l7 = t42;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 229, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t43 = gm_l9;
            uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
            gm_l9 = t44;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t45;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l11 = t45;
    }
    void * t46 = gm_l0;
    void * t47 = GM_LD(void *, (((uint8_t *)t46) + 8));
    uint64_t t48 = GM_LD(uint64_t, ((((uint8_t *)t46) + 8) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint64_t t51 = (uintptr_t)t49;
    uint64_t t52 = (uintptr_t)t50;
    if (t51 > t52 || t52 > (uintptr_t)t48) gm_trap_slice(t51, t52, t48, gm_srct4c97p4hek1p, 233, 14);
    uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)t49;
    gm_b16_8 t54;
    GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t47 + (uintptr_t)t49 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
    gm_l12 = t54;
    gm_l13 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t55 = gm_l13;
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
            uint8_t t57 = (t55 < t56);
            if (!t57) {
                goto gm_lb6;
            }
            {
                void * t58 = GM_LD(void *, ((uint8_t *)&gm_l12));
                uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                uint64_t t60 = gm_l13;
                {
                    {
                        uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)t58) + (uintptr_t)t60 * 1));
                        gm_l14 = t61;
                        uint8_t t62 = gm_l14;
                        uint8_t t63 = (!(t62 == ((uint8_t)95ULL)));
                        if (t63) {
                            void * t64 = (void *)((uint8_t *)&F.l11);
                            uint8_t t65 = gm_l14;
                            gm_b0_1 t66 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb9;
                    }
gm_lb10:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 233, 5);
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
    gm_b16_8 t69 = gm_l6;
    gm_l15 = t69;
    gm_l16 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t70 = gm_l16;
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
            uint8_t t72 = (t70 < t71);
            if (!t72) {
                goto gm_lb11;
            }
            {
                void * t73 = GM_LD(void *, ((uint8_t *)&gm_l15));
                uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint64_t t75 = gm_l16;
                {
                    {
                        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)t73) + (uintptr_t)t75 * 1));
                        gm_l17 = t76;
                        uint8_t t77 = gm_l17;
                        uint8_t t78 = (!(t77 == ((uint8_t)95ULL)));
                        if (t78) {
                            void * t79 = (void *)((uint8_t *)&F.l11);
                            uint8_t t80 = gm_l17;
                            gm_b0_1 t81 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t79, t80);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb14;
                    }
gm_lb15:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 236, 5);
                }
gm_lb14:;
            }
gm_lb13:;
            uint64_t t82 = gm_l16;
            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
            gm_l16 = t83;
        }
    }
gm_lb11:;
    {
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
        gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
        uint32_t t86 = gm_l1;
        gm_f_parse_valid_9fjef3j_sso7d0d((void *)&F.l18, (void *)NULL, cx, NULL, t85, t86);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint32_t t87 = gm_l1;
    uint8_t t88 = ((t87 == ((uint32_t)16ULL)));
    if (t88) {
        int64_t t89 = gm_l4;
        int64_t t90 = gm_l7;
        int64_t r91; bool o92 = __builtin_mul_overflow(((int64_t)4LL), t90, &r91);
        if (o92) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 241, 61);
        int64_t t93 = r91;
        int64_t r94; bool o95 = __builtin_sub_overflow(t89, t93, &r94);
        if (o95) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 241, 55);
        int64_t t96 = r94;
        gm_tbil905j7kv47 t97 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9_sso7d0d((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t97, ((uint32_t)2ULL), t96);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        int64_t t98 = gm_l4;
        int64_t t99 = gm_l7;
        int64_t r100; bool o101 = __builtin_sub_overflow(t98, t99, &r100);
        if (o101) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 242, 32);
        int64_t t102 = r100;
        gm_tbil905j7kv47 t103 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
        gm_f_scaled_ufcgnm9_sso7d0d((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t103, ((uint32_t)10ULL), t102);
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
inline __attribute__((aligned(4))) uint8_t gm_f_fraction_follows_ivbj04h(void * a0, uint32_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fraction_follows_ivbj04h F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* c */
    uint8_t gm_l4; /* first_is_digit */
    uint64_t gm_l5; /* j */
    GM_STACK_CHECK_SHALLOW(&F, 205u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    {
        {
            void * t7 = gm_l0;
            uint64_t t8 = gm_l2;
            gm_tqs5p4n2tq19v t9 = gm_f_byte_b4v8vul(t7, t8);
            gm_l6 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l6))[1] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
            gm_l3 = t11;
            uint8_t t12 = gm_l3;
            uint8_t t13 = gm_f_is_digit_2hoggnj(t12);
            gm_l4 = t13;
            goto gm_lb1;
        }
gm_lb2:;
        gm_l4 = ((uint8_t)0);
    }
gm_lb1:;
    uint32_t t14 = gm_l1;
    uint8_t t15 = ((t14 == ((uint32_t)10ULL)));
    if (t15) {
        uint8_t t16 = gm_l4;
        F.ret = t16;
        goto gm_fret;
    }
    uint64_t t17 = gm_l2;
    gm_l5 = t17;
    {
        for (;;) {
            uint64_t t18 = gm_l5;
            void * t19 = gm_l0;
            uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t19) + 8) + 8));
            uint8_t t21 = (t18 < t20);
            if (!t21) {
                goto gm_lb3;
            }
            void * t22 = gm_l0;
            void * t23 = GM_LD(void *, (((uint8_t *)t22) + 8));
            uint64_t t24 = GM_LD(uint64_t, ((((uint8_t *)t22) + 8) + 8));
            uint64_t t25 = gm_l5;
            if ((uintptr_t)t25 >= (uintptr_t)(t24)) gm_trap_index((uintptr_t)t25, t24, gm_srct4c97p4hek1p, 138, 50);
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t23) + (uintptr_t)t25 * 1));
            uint8_t t27 = gm_f_is_hex_digit_9lads51(t26);
            if (t27) {
                gm_l7 = ((uint8_t)1);
            } else {
                void * t28 = gm_l0;
                void * t29 = GM_LD(void *, (((uint8_t *)t28) + 8));
                uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 8) + 8));
                uint64_t t31 = gm_l5;
                if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srct4c97p4hek1p, 138, 64);
                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)t29) + (uintptr_t)t31 * 1));
                uint8_t t33 = ((t32 == ((uint8_t)95ULL)));
                gm_l7 = t33;
            }
            uint8_t t34 = gm_l7;
            if (!t34) {
                goto gm_lb3;
            }
            {
                uint64_t t35 = gm_l5;
                uint64_t r36; bool o37 = __builtin_add_overflow(t35, ((uint64_t)1ULL), &r36);
                if (o37) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 138, 84);
                uint64_t t38 = r36;
                gm_l5 = t38;
            }
gm_lb5:;
        }
    }
gm_lb3:;
    uint8_t t39 = gm_l4;
    if (t39) {
        gm_l8 = ((uint8_t)1);
    } else {
        void * t40 = gm_l0;
        uint64_t t41 = gm_l5;
        gm_tqs5p4n2tq19v t42 = gm_f_byte_b4v8vul(t40, t41);
        gm_tqs5p4n2tq19v t43;
        GM_ST(uint8_t, ((uint8_t *)&t43), ((uint8_t)112ULL));
        ((uint8_t *)&t43)[1] = 1;
        uint8_t t44 = (gm_eqb44cb3cf1n(((uint8_t *)&t42), ((uint8_t *)&t43)));
        gm_l8 = t44;
    }
    uint8_t t45 = gm_l8;
    F.ret = t45;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_int_suffix_j594l00 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* digits */
    uint32_t gm_l2; /* width */
    uint8_t gm_l3; /* valid */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 648u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_taari1s0m51a7 gm_l11;
    gm_b16_8 t12 = gm_l0;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s6groq37ram3h));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(5));
    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
    if (t14) {
        gm_tj2m9dbh1ekv6 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    gm_b16_8 t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s0i3i86nphpsh));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
    uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
    if (t18) {
        gm_tj2m9dbh1ekv6 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = (uintptr_t)((uint64_t)1ULL);
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t21) gm_trap_slice(t22, t23, t21, gm_srct4c97p4hek1p, 514, 15);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)1ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)1ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l1 = t25;
    {
        {
            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srct4c97p4hek1p, 515, 8);
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
            gm_tqs5p4n2tq19v t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)117ULL));
            GM_ST(uint8_t, ((uint8_t *)&t29 + 1), ((uint8_t)105ULL));
            uint8_t t30 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 0, ((uint8_t *)&t28))) t30 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 1, ((uint8_t *)&t28))) t30 = 1;
            uint8_t t31 = (uint8_t)(t30);
            if (!t31) {
                goto gm_lb2;
            }
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t33 = (t32 > ((uint64_t)0ULL));
            if (!t33) {
                goto gm_lb2;
            }
            gm_b16_8 t34 = gm_l1;
            uint8_t t35 = gm_f_all_digits_e77c2k1(t34);
            if (!t35) {
                goto gm_lb2;
            }
            gm_l2 = ((uint32_t)0ULL);
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t36 <= ((uint64_t)3ULL));
            if (t37) {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t41 = (!(t40 == ((uint8_t)48ULL)));
                gm_l8 = t41;
            } else {
                gm_l8 = ((uint8_t)0);
            }
            uint8_t t42 = gm_l8;
            gm_l3 = t42;
            uint8_t t43 = gm_l3;
            if (t43) {
                gm_b16_8 t44 = gm_l1;
                gm_l4 = t44;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t45 = gm_l5;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t47 = (t45 < t46);
                        if (!t47) {
                            goto gm_lb3;
                        }
                        {
                            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t50 = gm_l5;
                            {
                                {
                                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1));
                                    gm_l6 = t51;
                                    uint32_t t52 = gm_l2;
                                    uint32_t r53; bool o54 = __builtin_mul_overflow(t52, ((uint32_t)10ULL), &r53);
                                    if (o54) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t55 = r53;
                                    uint8_t t56 = gm_l6;
                                    uint8_t x59 = t56;
                                    uint8_t r57 = (uint8_t)(x59 - ((uint8_t)48ULL)); bool o58 = r57 > x59;
                                    if (o58) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 519, 56);
                                    uint8_t t60 = r57;
                                    uint32_t t61 = (uint32_t)t60;
                                    uint32_t r62; bool o63 = __builtin_add_overflow(t55, t61, &r62);
                                    if (o63) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t64 = r62;
                                    gm_l2 = t64;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 519, 13);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t65 = gm_l5;
                        uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t66;
                    }
                }
gm_lb3:;
                uint32_t t67 = gm_l2;
                gm_l7 = t67;
                uint32_t t68 = gm_l7;
                uint8_t t69 = (((uint32_t)1ULL) <= t68);
                if (t69) {
                    uint32_t t70 = gm_l7;
                    uint8_t t71 = (t70 <= ((uint32_t)128ULL));
                    gm_l9 = t71;
                } else {
                    gm_l9 = ((uint8_t)0);
                }
                uint8_t t72 = gm_l9;
                gm_l3 = t72;
            }
            uint8_t t73 = gm_l3;
            uint8_t t74 = (uint8_t)!t73;
            if (t74) {
                gm_b16_8 t75 = gm_l0;
                gm_tnpifv20irnph t76;
                GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
                gm_b16_8 t77 = gm_f_format_1kivsu4((void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t78);
                goto gm_fdone;
            }
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_srct4c97p4hek1p, 525, 12);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t82 = ((t81 == ((uint8_t)117ULL)));
            if (t82) {
                uint32_t t83 = gm_l2;
                gm_tj2m9dbh1ekv6 t84;
                GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t84 + 4), t83);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
                GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t84);
                goto gm_fdone;
            }
            uint32_t t85 = gm_l2;
            gm_tj2m9dbh1ekv6 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t86 + 4), t85);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t86);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t87 = gm_l0;
    gm_taari1s0m51a7 t88 = gm_f_float_suffix_lh8qbg0(t87);
    gm_l11 = t88;
    {
        {
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t89) {
                goto gm_lb9;
            }
            gm_l10 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l10 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 528, 8);
    }
gm_lb8:;
    uint8_t t90 = gm_l10;
    if (t90) {
        gm_b16_8 t91 = gm_l0;
        gm_tnpifv20irnph t92;
        GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
        gm_b16_8 t93 = gm_f_format_3rm05av((void *)NULL, cx, NULL, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t94);
        goto gm_fdone;
    }
    gm_b16_8 t95 = gm_l0;
    gm_tnpifv20irnph t96;
    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
    gm_b16_8 t97 = gm_f_format_16f92bp((void *)NULL, cx, NULL, t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t98);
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
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_int_suffix_j594l00 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* digits */
    uint32_t gm_l2; /* width */
    uint8_t gm_l3; /* valid */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 648u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_taari1s0m51a7 gm_l11;
    gm_b16_8 t12 = gm_l0;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s6groq37ram3h));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(5));
    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
    if (t14) {
        gm_tj2m9dbh1ekv6 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    gm_b16_8 t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s0i3i86nphpsh));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
    uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
    if (t18) {
        gm_tj2m9dbh1ekv6 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = (uintptr_t)((uint64_t)1ULL);
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t21) gm_trap_slice(t22, t23, t21, gm_srct4c97p4hek1p, 514, 15);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)1ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)1ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l1 = t25;
    {
        {
            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srct4c97p4hek1p, 515, 8);
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
            gm_tqs5p4n2tq19v t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)117ULL));
            GM_ST(uint8_t, ((uint8_t *)&t29 + 1), ((uint8_t)105ULL));
            uint8_t t30 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 0, ((uint8_t *)&t28))) t30 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 1, ((uint8_t *)&t28))) t30 = 1;
            uint8_t t31 = (uint8_t)(t30);
            if (!t31) {
                goto gm_lb2;
            }
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t33 = (t32 > ((uint64_t)0ULL));
            if (!t33) {
                goto gm_lb2;
            }
            gm_b16_8 t34 = gm_l1;
            uint8_t t35 = gm_f_all_digits_e77c2k1(t34);
            if (!t35) {
                goto gm_lb2;
            }
            gm_l2 = ((uint32_t)0ULL);
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t36 <= ((uint64_t)3ULL));
            if (t37) {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t41 = (!(t40 == ((uint8_t)48ULL)));
                gm_l8 = t41;
            } else {
                gm_l8 = ((uint8_t)0);
            }
            uint8_t t42 = gm_l8;
            gm_l3 = t42;
            uint8_t t43 = gm_l3;
            if (t43) {
                gm_b16_8 t44 = gm_l1;
                gm_l4 = t44;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t45 = gm_l5;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t47 = (t45 < t46);
                        if (!t47) {
                            goto gm_lb3;
                        }
                        {
                            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t50 = gm_l5;
                            {
                                {
                                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1));
                                    gm_l6 = t51;
                                    uint32_t t52 = gm_l2;
                                    uint32_t r53; bool o54 = __builtin_mul_overflow(t52, ((uint32_t)10ULL), &r53);
                                    if (o54) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t55 = r53;
                                    uint8_t t56 = gm_l6;
                                    uint8_t x59 = t56;
                                    uint8_t r57 = (uint8_t)(x59 - ((uint8_t)48ULL)); bool o58 = r57 > x59;
                                    if (o58) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 519, 56);
                                    uint8_t t60 = r57;
                                    uint32_t t61 = (uint32_t)t60;
                                    uint32_t r62; bool o63 = __builtin_add_overflow(t55, t61, &r62);
                                    if (o63) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t64 = r62;
                                    gm_l2 = t64;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 519, 13);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t65 = gm_l5;
                        uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t66;
                    }
                }
gm_lb3:;
                uint32_t t67 = gm_l2;
                gm_l7 = t67;
                uint32_t t68 = gm_l7;
                uint8_t t69 = (((uint32_t)1ULL) <= t68);
                if (t69) {
                    uint32_t t70 = gm_l7;
                    uint8_t t71 = (t70 <= ((uint32_t)128ULL));
                    gm_l9 = t71;
                } else {
                    gm_l9 = ((uint8_t)0);
                }
                uint8_t t72 = gm_l9;
                gm_l3 = t72;
            }
            uint8_t t73 = gm_l3;
            uint8_t t74 = (uint8_t)!t73;
            if (t74) {
                gm_b16_8 t75 = gm_l0;
                gm_tnpifv20irnph t76;
                GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
                gm_b16_8 t77 = gm_f_format_1kivsu4_s3ehn79((void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t78);
                goto gm_fdone;
            }
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_srct4c97p4hek1p, 525, 12);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t82 = ((t81 == ((uint8_t)117ULL)));
            if (t82) {
                uint32_t t83 = gm_l2;
                gm_tj2m9dbh1ekv6 t84;
                GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t84 + 4), t83);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
                GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t84);
                goto gm_fdone;
            }
            uint32_t t85 = gm_l2;
            gm_tj2m9dbh1ekv6 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t86 + 4), t85);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t86);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t87 = gm_l0;
    gm_taari1s0m51a7 t88 = gm_f_float_suffix_lh8qbg0(t87);
    gm_l11 = t88;
    {
        {
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t89) {
                goto gm_lb9;
            }
            gm_l10 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l10 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 528, 8);
    }
gm_lb8:;
    uint8_t t90 = gm_l10;
    if (t90) {
        gm_b16_8 t91 = gm_l0;
        gm_tnpifv20irnph t92;
        GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
        gm_b16_8 t93 = gm_f_format_3rm05av_s3ehn79((void *)NULL, cx, NULL, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t94);
        goto gm_fdone;
    }
    gm_b16_8 t95 = gm_l0;
    gm_tnpifv20irnph t96;
    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
    gm_b16_8 t97 = gm_f_format_16f92bp_s3ehn79((void *)NULL, cx, NULL, t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t98);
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
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_int_suffix_j594l00 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* digits */
    uint32_t gm_l2; /* width */
    uint8_t gm_l3; /* valid */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 648u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_taari1s0m51a7 gm_l11;
    gm_b16_8 t12 = gm_l0;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s6groq37ram3h));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(5));
    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
    if (t14) {
        gm_tj2m9dbh1ekv6 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    gm_b16_8 t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s0i3i86nphpsh));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
    uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
    if (t18) {
        gm_tj2m9dbh1ekv6 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = (uintptr_t)((uint64_t)1ULL);
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t21) gm_trap_slice(t22, t23, t21, gm_srct4c97p4hek1p, 514, 15);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)1ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)1ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l1 = t25;
    {
        {
            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srct4c97p4hek1p, 515, 8);
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
            gm_tqs5p4n2tq19v t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)117ULL));
            GM_ST(uint8_t, ((uint8_t *)&t29 + 1), ((uint8_t)105ULL));
            uint8_t t30 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 0, ((uint8_t *)&t28))) t30 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 1, ((uint8_t *)&t28))) t30 = 1;
            uint8_t t31 = (uint8_t)(t30);
            if (!t31) {
                goto gm_lb2;
            }
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t33 = (t32 > ((uint64_t)0ULL));
            if (!t33) {
                goto gm_lb2;
            }
            gm_b16_8 t34 = gm_l1;
            uint8_t t35 = gm_f_all_digits_e77c2k1(t34);
            if (!t35) {
                goto gm_lb2;
            }
            gm_l2 = ((uint32_t)0ULL);
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t36 <= ((uint64_t)3ULL));
            if (t37) {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t41 = (!(t40 == ((uint8_t)48ULL)));
                gm_l8 = t41;
            } else {
                gm_l8 = ((uint8_t)0);
            }
            uint8_t t42 = gm_l8;
            gm_l3 = t42;
            uint8_t t43 = gm_l3;
            if (t43) {
                gm_b16_8 t44 = gm_l1;
                gm_l4 = t44;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t45 = gm_l5;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t47 = (t45 < t46);
                        if (!t47) {
                            goto gm_lb3;
                        }
                        {
                            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t50 = gm_l5;
                            {
                                {
                                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1));
                                    gm_l6 = t51;
                                    uint32_t t52 = gm_l2;
                                    uint32_t r53; bool o54 = __builtin_mul_overflow(t52, ((uint32_t)10ULL), &r53);
                                    if (o54) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t55 = r53;
                                    uint8_t t56 = gm_l6;
                                    uint8_t x59 = t56;
                                    uint8_t r57 = (uint8_t)(x59 - ((uint8_t)48ULL)); bool o58 = r57 > x59;
                                    if (o58) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 519, 56);
                                    uint8_t t60 = r57;
                                    uint32_t t61 = (uint32_t)t60;
                                    uint32_t r62; bool o63 = __builtin_add_overflow(t55, t61, &r62);
                                    if (o63) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t64 = r62;
                                    gm_l2 = t64;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 519, 13);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t65 = gm_l5;
                        uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t66;
                    }
                }
gm_lb3:;
                uint32_t t67 = gm_l2;
                gm_l7 = t67;
                uint32_t t68 = gm_l7;
                uint8_t t69 = (((uint32_t)1ULL) <= t68);
                if (t69) {
                    uint32_t t70 = gm_l7;
                    uint8_t t71 = (t70 <= ((uint32_t)128ULL));
                    gm_l9 = t71;
                } else {
                    gm_l9 = ((uint8_t)0);
                }
                uint8_t t72 = gm_l9;
                gm_l3 = t72;
            }
            uint8_t t73 = gm_l3;
            uint8_t t74 = (uint8_t)!t73;
            if (t74) {
                gm_b16_8 t75 = gm_l0;
                gm_tnpifv20irnph t76;
                GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
                gm_b16_8 t77 = gm_f_format_1kivsu4_s8bq5vr((void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t78);
                goto gm_fdone;
            }
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_srct4c97p4hek1p, 525, 12);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t82 = ((t81 == ((uint8_t)117ULL)));
            if (t82) {
                uint32_t t83 = gm_l2;
                gm_tj2m9dbh1ekv6 t84;
                GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t84 + 4), t83);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
                GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t84);
                goto gm_fdone;
            }
            uint32_t t85 = gm_l2;
            gm_tj2m9dbh1ekv6 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t86 + 4), t85);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t86);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t87 = gm_l0;
    gm_taari1s0m51a7 t88 = gm_f_float_suffix_lh8qbg0(t87);
    gm_l11 = t88;
    {
        {
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t89) {
                goto gm_lb9;
            }
            gm_l10 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l10 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 528, 8);
    }
gm_lb8:;
    uint8_t t90 = gm_l10;
    if (t90) {
        gm_b16_8 t91 = gm_l0;
        gm_tnpifv20irnph t92;
        GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
        gm_b16_8 t93 = gm_f_format_3rm05av_s8bq5vr((void *)NULL, cx, NULL, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t94);
        goto gm_fdone;
    }
    gm_b16_8 t95 = gm_l0;
    gm_tnpifv20irnph t96;
    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
    gm_b16_8 t97 = gm_f_format_16f92bp_s8bq5vr((void *)NULL, cx, NULL, t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t98);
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
__attribute__((aligned(4))) void gm_f_int_suffix_j594l00_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_int_suffix_j594l00 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* digits */
    uint32_t gm_l2; /* width */
    uint8_t gm_l3; /* valid */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint8_t gm_l6; /* c */
    uint32_t gm_l7; /* <tmp> */
    GM_STACK_CHECK(&F, 648u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    gm_taari1s0m51a7 gm_l11;
    gm_b16_8 t12 = gm_l0;
    gm_b16_8 t13;
    GM_ST(void *, (uint8_t *)&t13, (void *)(gm_s6groq37ram3h));
    GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(5));
    uint8_t t14 = (gm_eq0iqiubfm7e(((uint8_t *)&t12), ((uint8_t *)&t13)));
    if (t14) {
        gm_tj2m9dbh1ekv6 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t15);
        goto gm_fdone;
    }
    gm_b16_8 t16 = gm_l0;
    gm_b16_8 t17;
    GM_ST(void *, (uint8_t *)&t17, (void *)(gm_s0i3i86nphpsh));
    GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(5));
    uint8_t t18 = (gm_eq0iqiubfm7e(((uint8_t *)&t16), ((uint8_t *)&t17)));
    if (t18) {
        gm_tj2m9dbh1ekv6 t19;
        GM_ST(uint8_t, (uint8_t *)&t19 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t19 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t19 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)3ULL));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t19);
        goto gm_fdone;
    }
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t22 = (uintptr_t)((uint64_t)1ULL);
    uint64_t t23 = (uintptr_t)t21;
    if (t22 > t23 || t23 > (uintptr_t)t21) gm_trap_slice(t22, t23, t21, gm_srct4c97p4hek1p, 514, 15);
    uint64_t t24 = ((uintptr_t)t21) - (uintptr_t)((uint64_t)1ULL);
    gm_b16_8 t25;
    GM_ST(void *, (uint8_t *)&t25, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)1ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t25 + 8, (uintptr_t)(t24));
    gm_l1 = t25;
    {
        {
            void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t27, gm_srct4c97p4hek1p, 515, 8);
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
            gm_tqs5p4n2tq19v t29;
            GM_ST(uint8_t, ((uint8_t *)&t29 + 0), ((uint8_t)117ULL));
            GM_ST(uint8_t, ((uint8_t *)&t29 + 1), ((uint8_t)105ULL));
            uint8_t t30 = 0;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 0, ((uint8_t *)&t28))) t30 = 1;
            if (gm_eqjmccqdb90f(((uint8_t *)&t29) + 1, ((uint8_t *)&t28))) t30 = 1;
            uint8_t t31 = (uint8_t)(t30);
            if (!t31) {
                goto gm_lb2;
            }
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t33 = (t32 > ((uint64_t)0ULL));
            if (!t33) {
                goto gm_lb2;
            }
            gm_b16_8 t34 = gm_l1;
            uint8_t t35 = gm_f_all_digits_e77c2k1(t34);
            if (!t35) {
                goto gm_lb2;
            }
            gm_l2 = ((uint32_t)0ULL);
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t37 = (t36 <= ((uint64_t)3ULL));
            if (t37) {
                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)t38) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t41 = (!(t40 == ((uint8_t)48ULL)));
                gm_l8 = t41;
            } else {
                gm_l8 = ((uint8_t)0);
            }
            uint8_t t42 = gm_l8;
            gm_l3 = t42;
            uint8_t t43 = gm_l3;
            if (t43) {
                gm_b16_8 t44 = gm_l1;
                gm_l4 = t44;
                gm_l5 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t45 = gm_l5;
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint8_t t47 = (t45 < t46);
                        if (!t47) {
                            goto gm_lb3;
                        }
                        {
                            void * t48 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            uint64_t t50 = gm_l5;
                            {
                                {
                                    uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)t48) + (uintptr_t)t50 * 1));
                                    gm_l6 = t51;
                                    uint32_t t52 = gm_l2;
                                    uint32_t r53; bool o54 = __builtin_mul_overflow(t52, ((uint32_t)10ULL), &r53);
                                    if (o54) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t55 = r53;
                                    uint8_t t56 = gm_l6;
                                    uint8_t x59 = t56;
                                    uint8_t r57 = (uint8_t)(x59 - ((uint8_t)48ULL)); bool o58 = r57 > x59;
                                    if (o58) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 519, 56);
                                    uint8_t t60 = r57;
                                    uint32_t t61 = (uint32_t)t60;
                                    uint32_t r62; bool o63 = __builtin_add_overflow(t55, t61, &r62);
                                    if (o63) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 519, 39);
                                    uint32_t t64 = r62;
                                    gm_l2 = t64;
                                    goto gm_lb6;
                                }
gm_lb7:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 519, 13);
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint64_t t65 = gm_l5;
                        uint64_t t66 = (uint64_t)((uint64_t)t65 + (uint64_t)((uint64_t)1ULL));
                        gm_l5 = t66;
                    }
                }
gm_lb3:;
                uint32_t t67 = gm_l2;
                gm_l7 = t67;
                uint32_t t68 = gm_l7;
                uint8_t t69 = (((uint32_t)1ULL) <= t68);
                if (t69) {
                    uint32_t t70 = gm_l7;
                    uint8_t t71 = (t70 <= ((uint32_t)128ULL));
                    gm_l9 = t71;
                } else {
                    gm_l9 = ((uint8_t)0);
                }
                uint8_t t72 = gm_l9;
                gm_l3 = t72;
            }
            uint8_t t73 = gm_l3;
            uint8_t t74 = (uint8_t)!t73;
            if (t74) {
                gm_b16_8 t75 = gm_l0;
                gm_tnpifv20irnph t76;
                GM_ST(gm_b16_8, ((uint8_t *)&t76 + 0), t75);
                gm_b16_8 t77 = gm_f_format_1kivsu4_sso7d0d((void *)NULL, cx, NULL, t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t78 = GM_LD(gm_b16_8, ((uint8_t *)&t77));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t78);
                goto gm_fdone;
            }
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l0));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_srct4c97p4hek1p, 525, 12);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint8_t t82 = ((t81 == ((uint8_t)117ULL)));
            if (t82) {
                uint32_t t83 = gm_l2;
                gm_tj2m9dbh1ekv6 t84;
                GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t84 + 4), t83);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
                ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
                GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t84);
                goto gm_fdone;
            }
            uint32_t t85 = gm_l2;
            gm_tj2m9dbh1ekv6 t86;
            GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t86 + 4), t85);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 16, 0);
            ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 0;
            GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t86);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t87 = gm_l0;
    gm_taari1s0m51a7 t88 = gm_f_float_suffix_lh8qbg0(t87);
    gm_l11 = t88;
    {
        {
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t89) {
                goto gm_lb9;
            }
            gm_l10 = ((uint8_t)0);
            goto gm_lb8;
        }
gm_lb9:;
        {
            gm_l10 = ((uint8_t)1);
            goto gm_lb8;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 528, 8);
    }
gm_lb8:;
    uint8_t t90 = gm_l10;
    if (t90) {
        gm_b16_8 t91 = gm_l0;
        gm_tnpifv20irnph t92;
        GM_ST(gm_b16_8, ((uint8_t *)&t92 + 0), t91);
        gm_b16_8 t93 = gm_f_format_3rm05av_sso7d0d((void *)NULL, cx, NULL, t92);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t94 = GM_LD(gm_b16_8, ((uint8_t *)&t93));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t94);
        goto gm_fdone;
    }
    gm_b16_8 t95 = gm_l0;
    gm_tnpifv20irnph t96;
    GM_ST(gm_b16_8, ((uint8_t *)&t96 + 0), t95);
    gm_b16_8 t97 = gm_f_format_16f92bp_sso7d0d((void *)NULL, cx, NULL, t96);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
    GM_ST(uint8_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 4, 0);
    ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out))[0] = 1;
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tij245bdr7emd *)gm_out) + 8), t98);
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
extern __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
extern __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
extern __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
extern __attribute__((aligned(4))) void gm_f_int_value_cnmrbr4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t2lqu8jsj511d a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_char_4qk4vjp F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint32_t gm_l2; /* value */
    uint8_t gm_l3; /* b */
    uint32_t gm_l4; /* c */
    uint8_t gm_l5; /* x */
    gm_tb31k5l794t7p gm_l6; /* c */
    GM_STACK_CHECK(&F, 653u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l1 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 250, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    gm_l2 = ((uint32_t)0ULL);
    void * t14 = gm_l0;
    gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
    gm_l7 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
    if (t16) {
        uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
        gm_l3 = t17;
    } else {
        void * t18 = gm_l0;
        uint64_t t19 = gm_l1;
        void * t20 = gm_l0;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(30));
        gm_b0_1 t23 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t18, t19, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l0;
        uint64_t t25 = gm_l1;
        gm_b0_1 t26 = gm_f_emit_char_1ips8a1((void *)NULL, cx, NULL, t24, ((uint32_t)0ULL), t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t27 = gm_l3;
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)10ULL));
    GM_ST(uint8_t, ((uint8_t *)&t28 + 1), ((uint8_t)13ULL));
    uint8_t t29 = 0;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 0, ((uint8_t *)&t27))) t29 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 1, ((uint8_t *)&t27))) t29 = 1;
    uint8_t t30 = (uint8_t)(t29);
    if (t30) {
        void * t31 = gm_l0;
        uint64_t t32 = gm_l1;
        void * t33 = gm_l0;
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 24));
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(30));
        gm_b0_1 t36 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t31, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t37 = gm_l0;
        uint64_t t38 = gm_l1;
        gm_b0_1 t39 = gm_f_emit_char_1ips8a1((void *)NULL, cx, NULL, t37, ((uint32_t)0ULL), t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t40 = gm_l3;
    uint8_t t41 = ((t40 == ((uint8_t)39ULL)));
    if (t41) {
        void * t42 = gm_l0;
        void * t43 = gm_l0;
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t43) + 24));
        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
        if (o46) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 263, 9);
        uint64_t t47 = r45;
        GM_ST(uint64_t, (((uint8_t *)t42) + 24), t47);
        void * t48 = gm_l0;
        uint64_t t49 = gm_l1;
        void * t50 = gm_l0;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_skmai4uvseje8));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(23));
        gm_b0_1 t53 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t48, t49, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_l0;
        uint64_t t55 = gm_l1;
        gm_b0_1 t56 = gm_f_emit_char_1ips8a1((void *)NULL, cx, NULL, t54, ((uint32_t)0ULL), t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t57 = gm_l3;
    uint8_t t58 = ((t57 == ((uint8_t)92ULL)));
    if (t58) {
        void * t59 = gm_l0;
        gm_ts06tb4mldv43 t60 = gm_f_lex_escape_7pnp2v0((void *)NULL, cx, NULL, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t60;
        {
            {
                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t61) {
                    goto gm_lb2;
                }
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)0ULL));
                if (!t63) {
                    goto gm_lb2;
                }
                uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                gm_l4 = t64;
                uint32_t t65 = gm_l4;
                gm_l2 = t65;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t66) {
                    goto gm_lb3;
                }
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)1ULL));
                if (!t68) {
                    goto gm_lb3;
                }
                uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                gm_l5 = t69;
                uint8_t t70 = gm_l5;
                uint32_t t71 = (uint32_t)t70;
                gm_l2 = t71;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (t72) {
                    goto gm_lb4;
                }
                void * t73 = gm_l0;
                uint8_t t74 = gm_f_skip_to_closing_quote_qmb6ii3(t73);
                void * t75 = gm_l0;
                uint64_t t76 = gm_l1;
                gm_b0_1 t77 = gm_f_emit_char_1ips8a1((void *)NULL, cx, NULL, t75, ((uint32_t)0ULL), t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 269, 9);
        }
gm_lb1:;
    } else {
        void * t78 = gm_l0;
        gm_tb31k5l794t7p t79 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t78));
        gm_l6 = t79;
        void * t80 = gm_l0;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t r84; bool o85 = __builtin_add_overflow(t82, t83, &r84);
        if (o85) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 280, 9);
        uint64_t t86 = r84;
        GM_ST(uint64_t, (((uint8_t *)t80) + 24), t86);
        uint32_t t87 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l2 = t87;
    }
    void * t88 = gm_l0;
    gm_tqs5p4n2tq19v t89 = gm_f_peek_72bostn(t88);
    gm_tqs5p4n2tq19v t90;
    GM_ST(uint8_t, ((uint8_t *)&t90), ((uint8_t)39ULL));
    ((uint8_t *)&t90)[1] = 1;
    uint8_t t91 = (gm_eqb44cb3cf1n(((uint8_t *)&t89), ((uint8_t *)&t90)));
    if (t91) {
        void * t92 = gm_l0;
        void * t93 = gm_l0;
        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)t93) + 24));
        uint64_t r95; bool o96 = __builtin_add_overflow(t94, ((uint64_t)1ULL), &r95);
        if (o96) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 284, 9);
        uint64_t t97 = r95;
        GM_ST(uint64_t, (((uint8_t *)t92) + 24), t97);
    } else {
        void * t98 = gm_l0;
        uint8_t t99 = gm_f_skip_to_closing_quote_qmb6ii3(t98);
        if (t99) {
            void * t100 = gm_l0;
            uint64_t t101 = gm_l1;
            void * t102 = gm_l0;
            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t102) + 24));
            gm_b16_8 t104;
            GM_ST(void *, (uint8_t *)&t104, (void *)(gm_saoa4m7dh2vl3));
            GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(54));
            gm_b0_1 t105 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t100, t101, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t106 = gm_l0;
            uint64_t t107 = gm_l1;
            void * t108 = gm_l0;
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)t108) + 24));
            gm_b16_8 t110;
            GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sq9ngpqr0m7ek));
            GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(30));
            gm_b0_1 t111 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t106, t107, t109, t110);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t112 = gm_l0;
    uint32_t t113 = gm_l2;
    uint64_t t114 = gm_l1;
    gm_b0_1 t115 = gm_f_emit_char_1ips8a1((void *)NULL, cx, NULL, t112, t113, t114);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_char_4qk4vjp F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint32_t gm_l2; /* value */
    uint8_t gm_l3; /* b */
    uint32_t gm_l4; /* c */
    uint8_t gm_l5; /* x */
    gm_tb31k5l794t7p gm_l6; /* c */
    GM_STACK_CHECK(&F, 653u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l1 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 250, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    gm_l2 = ((uint32_t)0ULL);
    void * t14 = gm_l0;
    gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
    gm_l7 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
    if (t16) {
        uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
        gm_l3 = t17;
    } else {
        void * t18 = gm_l0;
        uint64_t t19 = gm_l1;
        void * t20 = gm_l0;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(30));
        gm_b0_1 t23 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t18, t19, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l0;
        uint64_t t25 = gm_l1;
        gm_b0_1 t26 = gm_f_emit_char_1ips8a1_s3ehn79((void *)NULL, cx, NULL, t24, ((uint32_t)0ULL), t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t27 = gm_l3;
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)10ULL));
    GM_ST(uint8_t, ((uint8_t *)&t28 + 1), ((uint8_t)13ULL));
    uint8_t t29 = 0;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 0, ((uint8_t *)&t27))) t29 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 1, ((uint8_t *)&t27))) t29 = 1;
    uint8_t t30 = (uint8_t)(t29);
    if (t30) {
        void * t31 = gm_l0;
        uint64_t t32 = gm_l1;
        void * t33 = gm_l0;
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 24));
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(30));
        gm_b0_1 t36 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t31, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t37 = gm_l0;
        uint64_t t38 = gm_l1;
        gm_b0_1 t39 = gm_f_emit_char_1ips8a1_s3ehn79((void *)NULL, cx, NULL, t37, ((uint32_t)0ULL), t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t40 = gm_l3;
    uint8_t t41 = ((t40 == ((uint8_t)39ULL)));
    if (t41) {
        void * t42 = gm_l0;
        void * t43 = gm_l0;
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t43) + 24));
        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
        if (o46) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 263, 9);
        uint64_t t47 = r45;
        GM_ST(uint64_t, (((uint8_t *)t42) + 24), t47);
        void * t48 = gm_l0;
        uint64_t t49 = gm_l1;
        void * t50 = gm_l0;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_skmai4uvseje8));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(23));
        gm_b0_1 t53 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t48, t49, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_l0;
        uint64_t t55 = gm_l1;
        gm_b0_1 t56 = gm_f_emit_char_1ips8a1_s3ehn79((void *)NULL, cx, NULL, t54, ((uint32_t)0ULL), t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t57 = gm_l3;
    uint8_t t58 = ((t57 == ((uint8_t)92ULL)));
    if (t58) {
        void * t59 = gm_l0;
        gm_ts06tb4mldv43 t60 = gm_f_lex_escape_7pnp2v0_s3ehn79((void *)NULL, cx, NULL, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t60;
        {
            {
                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t61) {
                    goto gm_lb2;
                }
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)0ULL));
                if (!t63) {
                    goto gm_lb2;
                }
                uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                gm_l4 = t64;
                uint32_t t65 = gm_l4;
                gm_l2 = t65;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t66) {
                    goto gm_lb3;
                }
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)1ULL));
                if (!t68) {
                    goto gm_lb3;
                }
                uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                gm_l5 = t69;
                uint8_t t70 = gm_l5;
                uint32_t t71 = (uint32_t)t70;
                gm_l2 = t71;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (t72) {
                    goto gm_lb4;
                }
                void * t73 = gm_l0;
                uint8_t t74 = gm_f_skip_to_closing_quote_qmb6ii3(t73);
                void * t75 = gm_l0;
                uint64_t t76 = gm_l1;
                gm_b0_1 t77 = gm_f_emit_char_1ips8a1_s3ehn79((void *)NULL, cx, NULL, t75, ((uint32_t)0ULL), t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 269, 9);
        }
gm_lb1:;
    } else {
        void * t78 = gm_l0;
        gm_tb31k5l794t7p t79 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t78));
        gm_l6 = t79;
        void * t80 = gm_l0;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t r84; bool o85 = __builtin_add_overflow(t82, t83, &r84);
        if (o85) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 280, 9);
        uint64_t t86 = r84;
        GM_ST(uint64_t, (((uint8_t *)t80) + 24), t86);
        uint32_t t87 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l2 = t87;
    }
    void * t88 = gm_l0;
    gm_tqs5p4n2tq19v t89 = gm_f_peek_72bostn(t88);
    gm_tqs5p4n2tq19v t90;
    GM_ST(uint8_t, ((uint8_t *)&t90), ((uint8_t)39ULL));
    ((uint8_t *)&t90)[1] = 1;
    uint8_t t91 = (gm_eqb44cb3cf1n(((uint8_t *)&t89), ((uint8_t *)&t90)));
    if (t91) {
        void * t92 = gm_l0;
        void * t93 = gm_l0;
        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)t93) + 24));
        uint64_t r95; bool o96 = __builtin_add_overflow(t94, ((uint64_t)1ULL), &r95);
        if (o96) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 284, 9);
        uint64_t t97 = r95;
        GM_ST(uint64_t, (((uint8_t *)t92) + 24), t97);
    } else {
        void * t98 = gm_l0;
        uint8_t t99 = gm_f_skip_to_closing_quote_qmb6ii3(t98);
        if (t99) {
            void * t100 = gm_l0;
            uint64_t t101 = gm_l1;
            void * t102 = gm_l0;
            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t102) + 24));
            gm_b16_8 t104;
            GM_ST(void *, (uint8_t *)&t104, (void *)(gm_saoa4m7dh2vl3));
            GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(54));
            gm_b0_1 t105 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t100, t101, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t106 = gm_l0;
            uint64_t t107 = gm_l1;
            void * t108 = gm_l0;
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)t108) + 24));
            gm_b16_8 t110;
            GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sq9ngpqr0m7ek));
            GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(30));
            gm_b0_1 t111 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t106, t107, t109, t110);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t112 = gm_l0;
    uint32_t t113 = gm_l2;
    uint64_t t114 = gm_l1;
    gm_b0_1 t115 = gm_f_emit_char_1ips8a1_s3ehn79((void *)NULL, cx, NULL, t112, t113, t114);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_char_4qk4vjp F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint32_t gm_l2; /* value */
    uint8_t gm_l3; /* b */
    uint32_t gm_l4; /* c */
    uint8_t gm_l5; /* x */
    gm_tb31k5l794t7p gm_l6; /* c */
    GM_STACK_CHECK(&F, 653u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l1 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 250, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    gm_l2 = ((uint32_t)0ULL);
    void * t14 = gm_l0;
    gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
    gm_l7 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
    if (t16) {
        uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
        gm_l3 = t17;
    } else {
        void * t18 = gm_l0;
        uint64_t t19 = gm_l1;
        void * t20 = gm_l0;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(30));
        gm_b0_1 t23 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t18, t19, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l0;
        uint64_t t25 = gm_l1;
        gm_b0_1 t26 = gm_f_emit_char_1ips8a1_s8bq5vr((void *)NULL, cx, NULL, t24, ((uint32_t)0ULL), t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t27 = gm_l3;
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)10ULL));
    GM_ST(uint8_t, ((uint8_t *)&t28 + 1), ((uint8_t)13ULL));
    uint8_t t29 = 0;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 0, ((uint8_t *)&t27))) t29 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 1, ((uint8_t *)&t27))) t29 = 1;
    uint8_t t30 = (uint8_t)(t29);
    if (t30) {
        void * t31 = gm_l0;
        uint64_t t32 = gm_l1;
        void * t33 = gm_l0;
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 24));
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(30));
        gm_b0_1 t36 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t31, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t37 = gm_l0;
        uint64_t t38 = gm_l1;
        gm_b0_1 t39 = gm_f_emit_char_1ips8a1_s8bq5vr((void *)NULL, cx, NULL, t37, ((uint32_t)0ULL), t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t40 = gm_l3;
    uint8_t t41 = ((t40 == ((uint8_t)39ULL)));
    if (t41) {
        void * t42 = gm_l0;
        void * t43 = gm_l0;
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t43) + 24));
        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
        if (o46) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 263, 9);
        uint64_t t47 = r45;
        GM_ST(uint64_t, (((uint8_t *)t42) + 24), t47);
        void * t48 = gm_l0;
        uint64_t t49 = gm_l1;
        void * t50 = gm_l0;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_skmai4uvseje8));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(23));
        gm_b0_1 t53 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t48, t49, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_l0;
        uint64_t t55 = gm_l1;
        gm_b0_1 t56 = gm_f_emit_char_1ips8a1_s8bq5vr((void *)NULL, cx, NULL, t54, ((uint32_t)0ULL), t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t57 = gm_l3;
    uint8_t t58 = ((t57 == ((uint8_t)92ULL)));
    if (t58) {
        void * t59 = gm_l0;
        gm_ts06tb4mldv43 t60 = gm_f_lex_escape_7pnp2v0_s8bq5vr((void *)NULL, cx, NULL, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t60;
        {
            {
                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t61) {
                    goto gm_lb2;
                }
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)0ULL));
                if (!t63) {
                    goto gm_lb2;
                }
                uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                gm_l4 = t64;
                uint32_t t65 = gm_l4;
                gm_l2 = t65;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t66) {
                    goto gm_lb3;
                }
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)1ULL));
                if (!t68) {
                    goto gm_lb3;
                }
                uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                gm_l5 = t69;
                uint8_t t70 = gm_l5;
                uint32_t t71 = (uint32_t)t70;
                gm_l2 = t71;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (t72) {
                    goto gm_lb4;
                }
                void * t73 = gm_l0;
                uint8_t t74 = gm_f_skip_to_closing_quote_qmb6ii3(t73);
                void * t75 = gm_l0;
                uint64_t t76 = gm_l1;
                gm_b0_1 t77 = gm_f_emit_char_1ips8a1_s8bq5vr((void *)NULL, cx, NULL, t75, ((uint32_t)0ULL), t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 269, 9);
        }
gm_lb1:;
    } else {
        void * t78 = gm_l0;
        gm_tb31k5l794t7p t79 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t78));
        gm_l6 = t79;
        void * t80 = gm_l0;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t r84; bool o85 = __builtin_add_overflow(t82, t83, &r84);
        if (o85) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 280, 9);
        uint64_t t86 = r84;
        GM_ST(uint64_t, (((uint8_t *)t80) + 24), t86);
        uint32_t t87 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l2 = t87;
    }
    void * t88 = gm_l0;
    gm_tqs5p4n2tq19v t89 = gm_f_peek_72bostn(t88);
    gm_tqs5p4n2tq19v t90;
    GM_ST(uint8_t, ((uint8_t *)&t90), ((uint8_t)39ULL));
    ((uint8_t *)&t90)[1] = 1;
    uint8_t t91 = (gm_eqb44cb3cf1n(((uint8_t *)&t89), ((uint8_t *)&t90)));
    if (t91) {
        void * t92 = gm_l0;
        void * t93 = gm_l0;
        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)t93) + 24));
        uint64_t r95; bool o96 = __builtin_add_overflow(t94, ((uint64_t)1ULL), &r95);
        if (o96) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 284, 9);
        uint64_t t97 = r95;
        GM_ST(uint64_t, (((uint8_t *)t92) + 24), t97);
    } else {
        void * t98 = gm_l0;
        uint8_t t99 = gm_f_skip_to_closing_quote_qmb6ii3(t98);
        if (t99) {
            void * t100 = gm_l0;
            uint64_t t101 = gm_l1;
            void * t102 = gm_l0;
            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t102) + 24));
            gm_b16_8 t104;
            GM_ST(void *, (uint8_t *)&t104, (void *)(gm_saoa4m7dh2vl3));
            GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(54));
            gm_b0_1 t105 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t100, t101, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t106 = gm_l0;
            uint64_t t107 = gm_l1;
            void * t108 = gm_l0;
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)t108) + 24));
            gm_b16_8 t110;
            GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sq9ngpqr0m7ek));
            GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(30));
            gm_b0_1 t111 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t106, t107, t109, t110);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t112 = gm_l0;
    uint32_t t113 = gm_l2;
    uint64_t t114 = gm_l1;
    gm_b0_1 t115 = gm_f_emit_char_1ips8a1_s8bq5vr((void *)NULL, cx, NULL, t112, t113, t114);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_char_4qk4vjp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_char_4qk4vjp F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint32_t gm_l2; /* value */
    uint8_t gm_l3; /* b */
    uint32_t gm_l4; /* c */
    uint8_t gm_l5; /* x */
    gm_tb31k5l794t7p gm_l6; /* c */
    GM_STACK_CHECK(&F, 653u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t6 = gm_l0;
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)t6) + 24));
    gm_l1 = t7;
    void * t8 = gm_l0;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 24));
    uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 250, 5);
    uint64_t t13 = r11;
    GM_ST(uint64_t, (((uint8_t *)t8) + 24), t13);
    gm_l2 = ((uint32_t)0ULL);
    void * t14 = gm_l0;
    gm_tqs5p4n2tq19v t15 = gm_f_peek_72bostn(t14);
    gm_l7 = t15;
    uint8_t t16 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
    if (t16) {
        uint8_t t17 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
        gm_l3 = t17;
    } else {
        void * t18 = gm_l0;
        uint64_t t19 = gm_l1;
        void * t20 = gm_l0;
        uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(30));
        gm_b0_1 t23 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t18, t19, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t24 = gm_l0;
        uint64_t t25 = gm_l1;
        gm_b0_1 t26 = gm_f_emit_char_1ips8a1_sso7d0d((void *)NULL, cx, NULL, t24, ((uint32_t)0ULL), t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t27 = gm_l3;
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)10ULL));
    GM_ST(uint8_t, ((uint8_t *)&t28 + 1), ((uint8_t)13ULL));
    uint8_t t29 = 0;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 0, ((uint8_t *)&t27))) t29 = 1;
    if (gm_eqjmccqdb90f(((uint8_t *)&t28) + 1, ((uint8_t *)&t27))) t29 = 1;
    uint8_t t30 = (uint8_t)(t29);
    if (t30) {
        void * t31 = gm_l0;
        uint64_t t32 = gm_l1;
        void * t33 = gm_l0;
        uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)t33) + 24));
        gm_b16_8 t35;
        GM_ST(void *, (uint8_t *)&t35, (void *)(gm_sq9ngpqr0m7ek));
        GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(30));
        gm_b0_1 t36 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t31, t32, t34, t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t37 = gm_l0;
        uint64_t t38 = gm_l1;
        gm_b0_1 t39 = gm_f_emit_char_1ips8a1_sso7d0d((void *)NULL, cx, NULL, t37, ((uint32_t)0ULL), t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t40 = gm_l3;
    uint8_t t41 = ((t40 == ((uint8_t)39ULL)));
    if (t41) {
        void * t42 = gm_l0;
        void * t43 = gm_l0;
        uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)t43) + 24));
        uint64_t r45; bool o46 = __builtin_add_overflow(t44, ((uint64_t)1ULL), &r45);
        if (o46) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 263, 9);
        uint64_t t47 = r45;
        GM_ST(uint64_t, (((uint8_t *)t42) + 24), t47);
        void * t48 = gm_l0;
        uint64_t t49 = gm_l1;
        void * t50 = gm_l0;
        uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)t50) + 24));
        gm_b16_8 t52;
        GM_ST(void *, (uint8_t *)&t52, (void *)(gm_skmai4uvseje8));
        GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(23));
        gm_b0_1 t53 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t48, t49, t51, t52);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t54 = gm_l0;
        uint64_t t55 = gm_l1;
        gm_b0_1 t56 = gm_f_emit_char_1ips8a1_sso7d0d((void *)NULL, cx, NULL, t54, ((uint32_t)0ULL), t55);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    uint8_t t57 = gm_l3;
    uint8_t t58 = ((t57 == ((uint8_t)92ULL)));
    if (t58) {
        void * t59 = gm_l0;
        gm_ts06tb4mldv43 t60 = gm_f_lex_escape_7pnp2v0_sso7d0d((void *)NULL, cx, NULL, t59);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l8 = t60;
        {
            {
                uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t61) {
                    goto gm_lb2;
                }
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)0ULL));
                if (!t63) {
                    goto gm_lb2;
                }
                uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                gm_l4 = t64;
                uint32_t t65 = gm_l4;
                gm_l2 = t65;
                goto gm_lb1;
            }
gm_lb2:;
            {
                uint8_t t66 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (!t66) {
                    goto gm_lb3;
                }
                uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)1ULL));
                if (!t68) {
                    goto gm_lb3;
                }
                uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                gm_l5 = t69;
                uint8_t t70 = gm_l5;
                uint32_t t71 = (uint32_t)t70;
                gm_l2 = t71;
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t72 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                if (t72) {
                    goto gm_lb4;
                }
                void * t73 = gm_l0;
                uint8_t t74 = gm_f_skip_to_closing_quote_qmb6ii3(t73);
                void * t75 = gm_l0;
                uint64_t t76 = gm_l1;
                gm_b0_1 t77 = gm_f_emit_char_1ips8a1_sso7d0d((void *)NULL, cx, NULL, t75, ((uint32_t)0ULL), t76);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb4:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 269, 9);
        }
gm_lb1:;
    } else {
        void * t78 = gm_l0;
        gm_tb31k5l794t7p t79 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t78));
        gm_l6 = t79;
        void * t80 = gm_l0;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
        uint64_t r84; bool o85 = __builtin_add_overflow(t82, t83, &r84);
        if (o85) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 280, 9);
        uint64_t t86 = r84;
        GM_ST(uint64_t, (((uint8_t *)t80) + 24), t86);
        uint32_t t87 = GM_LD(uint32_t, ((uint8_t *)&gm_l6));
        gm_l2 = t87;
    }
    void * t88 = gm_l0;
    gm_tqs5p4n2tq19v t89 = gm_f_peek_72bostn(t88);
    gm_tqs5p4n2tq19v t90;
    GM_ST(uint8_t, ((uint8_t *)&t90), ((uint8_t)39ULL));
    ((uint8_t *)&t90)[1] = 1;
    uint8_t t91 = (gm_eqb44cb3cf1n(((uint8_t *)&t89), ((uint8_t *)&t90)));
    if (t91) {
        void * t92 = gm_l0;
        void * t93 = gm_l0;
        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)t93) + 24));
        uint64_t r95; bool o96 = __builtin_add_overflow(t94, ((uint64_t)1ULL), &r95);
        if (o96) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 284, 9);
        uint64_t t97 = r95;
        GM_ST(uint64_t, (((uint8_t *)t92) + 24), t97);
    } else {
        void * t98 = gm_l0;
        uint8_t t99 = gm_f_skip_to_closing_quote_qmb6ii3(t98);
        if (t99) {
            void * t100 = gm_l0;
            uint64_t t101 = gm_l1;
            void * t102 = gm_l0;
            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)t102) + 24));
            gm_b16_8 t104;
            GM_ST(void *, (uint8_t *)&t104, (void *)(gm_saoa4m7dh2vl3));
            GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(54));
            gm_b0_1 t105 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t100, t101, t103, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t106 = gm_l0;
            uint64_t t107 = gm_l1;
            void * t108 = gm_l0;
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)t108) + 24));
            gm_b16_8 t110;
            GM_ST(void *, (uint8_t *)&t110, (void *)(gm_sq9ngpqr0m7ek));
            GM_ST(uintptr_t, (uint8_t *)&t110 + 8, (uintptr_t)(30));
            gm_b0_1 t111 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t106, t107, t109, t110);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    void * t112 = gm_l0;
    uint32_t t113 = gm_l2;
    uint64_t t114 = gm_l1;
    gm_b0_1 t115 = gm_f_emit_char_1ips8a1_sso7d0d((void *)NULL, cx, NULL, t112, t113, t114);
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
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_escape_7pnp2v0 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* b */
    gm_tqs5p4n2tq19v gm_l3; /* simple */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* hi */
    uint8_t gm_l6; /* low */
    gm_tb31k5l794t7p gm_l7; /* c */
    GM_STACK_CHECK(&F, 913u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l8;
    gm_ts06tb4mldv43 gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    void * t28 = gm_l0;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 24));
    gm_l1 = t29;
    void * t30 = gm_l0;
    void * t31 = gm_l0;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 320, 5);
    uint64_t t35 = r33;
    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    void * t36 = gm_l0;
    gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
    gm_l8 = t37;
    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
    if (t38) {
        uint8_t t39 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
        gm_l2 = t39;
    } else {
        gm_ts06tb4mldv43 t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    {
        {
            uint8_t t41 = gm_l2;
            uint8_t t42 = ((t41 == ((uint8_t)110ULL)));
            if (!t42) {
                goto gm_lb2;
            }
            gm_tqs5p4n2tq19v t43;
            GM_ST(uint8_t, ((uint8_t *)&t43), ((uint8_t)10ULL));
            ((uint8_t *)&t43)[1] = 1;
            gm_l3 = t43;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t44 = gm_l2;
            uint8_t t45 = ((t44 == ((uint8_t)114ULL)));
            if (!t45) {
                goto gm_lb3;
            }
            gm_tqs5p4n2tq19v t46;
            GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)13ULL));
            ((uint8_t *)&t46)[1] = 1;
            gm_l3 = t46;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t47 = gm_l2;
            uint8_t t48 = ((t47 == ((uint8_t)116ULL)));
            if (!t48) {
                goto gm_lb4;
            }
            gm_tqs5p4n2tq19v t49;
            GM_ST(uint8_t, ((uint8_t *)&t49), ((uint8_t)9ULL));
            ((uint8_t *)&t49)[1] = 1;
            gm_l3 = t49;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t50 = gm_l2;
            uint8_t t51 = ((t50 == ((uint8_t)48ULL)));
            if (!t51) {
                goto gm_lb5;
            }
            gm_tqs5p4n2tq19v t52;
            GM_ST(uint8_t, ((uint8_t *)&t52), ((uint8_t)0ULL));
            ((uint8_t *)&t52)[1] = 1;
            gm_l3 = t52;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t53 = gm_l2;
                    uint8_t t54 = ((t53 == ((uint8_t)92ULL)));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t55 = gm_l2;
                    uint8_t t56 = ((t55 == ((uint8_t)34ULL)));
                    if (!t56) {
                        goto gm_lb9;
                    }
                    goto gm_lb7;
                }
gm_lb9:;
                {
                    uint8_t t57 = gm_l2;
                    uint8_t t58 = ((t57 == ((uint8_t)39ULL)));
                    if (!t58) {
                        goto gm_lb10;
                    }
                    goto gm_lb7;
                }
gm_lb10:;
                goto gm_lb6;
            }
gm_lb7:;
            uint8_t t59 = gm_l2;
            gm_tqs5p4n2tq19v t60;
            GM_ST(uint8_t, ((uint8_t *)&t60), t59);
            ((uint8_t *)&t60)[1] = 1;
            gm_l3 = t60;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_tqs5p4n2tq19v t61;
            memset(&t61, 0, sizeof t61);
            gm_l3 = t61;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 322, 19);
    }
gm_lb1:;
    {
        {
            uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t62) {
                goto gm_lb13;
            }
            uint8_t t63 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l4 = t63;
            void * t64 = gm_l0;
            void * t65 = gm_l0;
            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t65) + 24));
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            if (o68) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 331, 9);
            uint64_t t69 = r67;
            GM_ST(uint64_t, (((uint8_t *)t64) + 24), t69);
            uint8_t t70 = gm_l4;
            uint32_t t71 = (uint32_t)t70;
            gm_tum2strs1ckr2 t72;
            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t72 + 4), t71);
            gm_ts06tb4mldv43 t73;
            GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
            GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t73), t72);
            ((uint8_t *)&t73)[8] = 1;
            F.ret = t73;
            goto gm_fret;
        }
gm_lb13:;
    }
gm_lb12:;
    {
        {
            uint8_t t74 = gm_l2;
            uint8_t t75 = ((t74 == ((uint8_t)120ULL)));
            if (!t75) {
                goto gm_lb15;
            }
            void * t76 = gm_l0;
            void * t77 = gm_l0;
            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 24));
            uint64_t r79; bool o80 = __builtin_add_overflow(t78, ((uint64_t)1ULL), &r79);
            if (o80) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 336, 13);
            uint64_t t81 = r79;
            GM_ST(uint64_t, (((uint8_t *)t76) + 24), t81);
            void * t82 = gm_l0;
            gm_tqs5p4n2tq19v t83 = gm_f_peek_72bostn(t82);
            gm_l10 = t83;
            uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
            if (t84) {
                uint8_t t85 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                gm_l5 = t85;
            } else {
                gm_l5 = ((uint8_t)0ULL);
            }
            void * t86 = gm_l0;
            gm_tqs5p4n2tq19v t87 = gm_f_peek_at_74p8lkq(t86, ((uint64_t)1ULL));
            gm_l11 = t87;
            uint8_t t88 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t88) {
                uint8_t t89 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
                gm_l6 = t89;
            } else {
                gm_l6 = ((uint8_t)0ULL);
            }
            {
                {
                    uint8_t t90 = gm_l5;
                    uint8_t t91 = gm_f_is_hex_digit_9lads51(t90);
                    if (!t91) {
                        goto gm_lb17;
                    }
                    uint8_t t92 = gm_l6;
                    uint8_t t93 = gm_f_is_hex_digit_9lads51(t92);
                    if (!t93) {
                        goto gm_lb17;
                    }
                    void * t94 = gm_l0;
                    void * t95 = gm_l0;
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)t95) + 24));
                    uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)2ULL), &r97);
                    if (o98) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 340, 17);
                    uint64_t t99 = r97;
                    GM_ST(uint64_t, (((uint8_t *)t94) + 24), t99);
                    uint8_t t100 = gm_l5;
                    uint32_t t101 = gm_f_digit_value_8ogbrqp(t100);
                    uint32_t r102; bool o103 = __builtin_mul_overflow(t101, ((uint32_t)16ULL), &r102);
                    if (o103) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t104 = r102;
                    uint8_t t105 = gm_l6;
                    uint32_t t106 = gm_f_digit_value_8ogbrqp(t105);
                    uint32_t r107; bool o108 = __builtin_add_overflow(t104, t106, &r107);
                    if (o108) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t109 = r107;
                    uint8_t t110 = (uint8_t)t109;
                    gm_tum2strs1ckr2 t111;
                    GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                    GM_ST(uint8_t, (uint8_t *)&t111 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 6, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 4), t110);
                    gm_ts06tb4mldv43 t112;
                    GM_ST(uint8_t, (uint8_t *)&t112 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t112 + 10, 0);
                    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t112), t111);
                    ((uint8_t *)&t112)[8] = 1;
                    F.ret = t112;
                    goto gm_fret;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                for (;;) {
                    void * t113 = gm_l0;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                    uint64_t t115 = gm_l1;
                    uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)4ULL), &r116);
                    if (o117) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 28);
                    uint64_t t118 = r116;
                    uint8_t t119 = (t114 < t118);
                    if (!t119) {
                        goto gm_lb18;
                    }
                    void * t120 = gm_l0;
                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                    void * t122 = gm_l0;
                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t122) + 8) + 8));
                    uint8_t t124 = (t121 < t123);
                    if (!t124) {
                        goto gm_lb18;
                    }
                    void * t125 = gm_l0;
                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 8));
                    uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 8) + 8));
                    void * t128 = gm_l0;
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                    if ((uintptr_t)t129 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t129, t127, gm_srct4c97p4hek1p, 343, 82);
                    uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t129 * 1));
                    uint8_t t131 = gm_f_is_hex_digit_9lads51(t130);
                    if (!t131) {
                        goto gm_lb18;
                    }
                    {
                        void * t132 = gm_l0;
                        void * t133 = gm_l0;
                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t133) + 24));
                        uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)1ULL), &r135);
                        if (o136) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 100);
                        uint64_t t137 = r135;
                        GM_ST(uint64_t, (((uint8_t *)t132) + 24), t137);
                    }
gm_lb20:;
                }
            }
gm_lb18:;
            void * t138 = gm_l0;
            uint64_t t139 = gm_l1;
            void * t140 = gm_l0;
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 24));
            gm_b16_8 t142;
            GM_ST(void *, (uint8_t *)&t142, (void *)(gm_smit2phoauonm));
            GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(60));
            gm_b0_1 t143 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t138, t139, t141, t142);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t144;
            memset(&t144, 0, sizeof t144);
            gm_l9 = t144;
            goto gm_lb14;
        }
gm_lb15:;
        {
            uint8_t t145 = gm_l2;
            uint8_t t146 = ((t145 == ((uint8_t)117ULL)));
            if (!t146) {
                goto gm_lb21;
            }
            void * t147 = gm_l0;
            void * t148 = gm_l0;
            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t148) + 24));
            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
            if (o151) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 348, 13);
            uint64_t t152 = r150;
            GM_ST(uint64_t, (((uint8_t *)t147) + 24), t152);
            void * t153 = gm_l0;
            uint64_t t154 = gm_l1;
            gm_ts06tb4mldv43 t155 = gm_f_lex_unicode_escape_ns81oou((void *)NULL, cx, NULL, t153, t154);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t155;
            goto gm_lb14;
        }
gm_lb21:;
        {
            {
                {
                    uint8_t t156 = gm_l2;
                    uint8_t t157 = ((t156 == ((uint8_t)10ULL)));
                    if (!t157) {
                        goto gm_lb24;
                    }
                    goto gm_lb23;
                }
gm_lb24:;
                {
                    uint8_t t158 = gm_l2;
                    uint8_t t159 = ((t158 == ((uint8_t)13ULL)));
                    if (!t159) {
                        goto gm_lb25;
                    }
                    goto gm_lb23;
                }
gm_lb25:;
                goto gm_lb22;
            }
gm_lb23:;
            gm_ts06tb4mldv43 t160;
            memset(&t160, 0, sizeof t160);
            gm_l9 = t160;
            goto gm_lb14;
        }
gm_lb22:;
        {
            void * t161 = gm_l0;
            gm_tb31k5l794t7p t162 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t161));
            gm_l7 = t162;
            void * t163 = gm_l0;
            void * t164 = gm_l0;
            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t164) + 24));
            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t r167; bool o168 = __builtin_add_overflow(t165, t166, &r167);
            if (o168) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 354, 13);
            uint64_t t169 = r167;
            GM_ST(uint64_t, (((uint8_t *)t163) + 24), t169);
            void * t170 = gm_l0;
            uint64_t t171 = gm_l1;
            void * t172 = gm_l0;
            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t172) + 24));
            void * t174 = gm_l0;
            void * t175 = GM_LD(void *, (((uint8_t *)t174) + 8));
            uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 8) + 8));
            uint64_t t177 = gm_l1;
            uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
            if (o179) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 355, 86);
            uint64_t t180 = r178;
            void * t181 = gm_l0;
            uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t181) + 24));
            uint64_t t183 = (uintptr_t)t180;
            uint64_t t184 = (uintptr_t)t182;
            if (t183 > t184 || t184 > (uintptr_t)t176) gm_trap_slice(t183, t184, t176, gm_srct4c97p4hek1p, 355, 79);
            uint64_t t185 = ((uintptr_t)t182) - (uintptr_t)t180;
            gm_b16_8 t186;
            GM_ST(void *, (uint8_t *)&t186, (void *)(((uint8_t *)t175 + (uintptr_t)t180 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(t185));
            gm_tnpifv20irnph t187;
            GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t186);
            gm_b16_8 t188 = gm_f_format_eue6enu((void *)NULL, cx, NULL, t187);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
            gm_b0_1 t190 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t170, t171, t173, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t191;
            memset(&t191, 0, sizeof t191);
            gm_l9 = t191;
            goto gm_lb14;
        }
gm_lb26:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 334, 5);
    }
gm_lb14:;
    gm_ts06tb4mldv43 t192 = gm_l9;
    F.ret = t192;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_escape_7pnp2v0 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* b */
    gm_tqs5p4n2tq19v gm_l3; /* simple */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* hi */
    uint8_t gm_l6; /* low */
    gm_tb31k5l794t7p gm_l7; /* c */
    GM_STACK_CHECK(&F, 913u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l8;
    gm_ts06tb4mldv43 gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    void * t28 = gm_l0;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 24));
    gm_l1 = t29;
    void * t30 = gm_l0;
    void * t31 = gm_l0;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 320, 5);
    uint64_t t35 = r33;
    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    void * t36 = gm_l0;
    gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
    gm_l8 = t37;
    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
    if (t38) {
        uint8_t t39 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
        gm_l2 = t39;
    } else {
        gm_ts06tb4mldv43 t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    {
        {
            uint8_t t41 = gm_l2;
            uint8_t t42 = ((t41 == ((uint8_t)110ULL)));
            if (!t42) {
                goto gm_lb2;
            }
            gm_tqs5p4n2tq19v t43;
            GM_ST(uint8_t, ((uint8_t *)&t43), ((uint8_t)10ULL));
            ((uint8_t *)&t43)[1] = 1;
            gm_l3 = t43;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t44 = gm_l2;
            uint8_t t45 = ((t44 == ((uint8_t)114ULL)));
            if (!t45) {
                goto gm_lb3;
            }
            gm_tqs5p4n2tq19v t46;
            GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)13ULL));
            ((uint8_t *)&t46)[1] = 1;
            gm_l3 = t46;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t47 = gm_l2;
            uint8_t t48 = ((t47 == ((uint8_t)116ULL)));
            if (!t48) {
                goto gm_lb4;
            }
            gm_tqs5p4n2tq19v t49;
            GM_ST(uint8_t, ((uint8_t *)&t49), ((uint8_t)9ULL));
            ((uint8_t *)&t49)[1] = 1;
            gm_l3 = t49;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t50 = gm_l2;
            uint8_t t51 = ((t50 == ((uint8_t)48ULL)));
            if (!t51) {
                goto gm_lb5;
            }
            gm_tqs5p4n2tq19v t52;
            GM_ST(uint8_t, ((uint8_t *)&t52), ((uint8_t)0ULL));
            ((uint8_t *)&t52)[1] = 1;
            gm_l3 = t52;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t53 = gm_l2;
                    uint8_t t54 = ((t53 == ((uint8_t)92ULL)));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t55 = gm_l2;
                    uint8_t t56 = ((t55 == ((uint8_t)34ULL)));
                    if (!t56) {
                        goto gm_lb9;
                    }
                    goto gm_lb7;
                }
gm_lb9:;
                {
                    uint8_t t57 = gm_l2;
                    uint8_t t58 = ((t57 == ((uint8_t)39ULL)));
                    if (!t58) {
                        goto gm_lb10;
                    }
                    goto gm_lb7;
                }
gm_lb10:;
                goto gm_lb6;
            }
gm_lb7:;
            uint8_t t59 = gm_l2;
            gm_tqs5p4n2tq19v t60;
            GM_ST(uint8_t, ((uint8_t *)&t60), t59);
            ((uint8_t *)&t60)[1] = 1;
            gm_l3 = t60;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_tqs5p4n2tq19v t61;
            memset(&t61, 0, sizeof t61);
            gm_l3 = t61;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 322, 19);
    }
gm_lb1:;
    {
        {
            uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t62) {
                goto gm_lb13;
            }
            uint8_t t63 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l4 = t63;
            void * t64 = gm_l0;
            void * t65 = gm_l0;
            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t65) + 24));
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            if (o68) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 331, 9);
            uint64_t t69 = r67;
            GM_ST(uint64_t, (((uint8_t *)t64) + 24), t69);
            uint8_t t70 = gm_l4;
            uint32_t t71 = (uint32_t)t70;
            gm_tum2strs1ckr2 t72;
            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t72 + 4), t71);
            gm_ts06tb4mldv43 t73;
            GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
            GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t73), t72);
            ((uint8_t *)&t73)[8] = 1;
            F.ret = t73;
            goto gm_fret;
        }
gm_lb13:;
    }
gm_lb12:;
    {
        {
            uint8_t t74 = gm_l2;
            uint8_t t75 = ((t74 == ((uint8_t)120ULL)));
            if (!t75) {
                goto gm_lb15;
            }
            void * t76 = gm_l0;
            void * t77 = gm_l0;
            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 24));
            uint64_t r79; bool o80 = __builtin_add_overflow(t78, ((uint64_t)1ULL), &r79);
            if (o80) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 336, 13);
            uint64_t t81 = r79;
            GM_ST(uint64_t, (((uint8_t *)t76) + 24), t81);
            void * t82 = gm_l0;
            gm_tqs5p4n2tq19v t83 = gm_f_peek_72bostn(t82);
            gm_l10 = t83;
            uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
            if (t84) {
                uint8_t t85 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                gm_l5 = t85;
            } else {
                gm_l5 = ((uint8_t)0ULL);
            }
            void * t86 = gm_l0;
            gm_tqs5p4n2tq19v t87 = gm_f_peek_at_74p8lkq(t86, ((uint64_t)1ULL));
            gm_l11 = t87;
            uint8_t t88 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t88) {
                uint8_t t89 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
                gm_l6 = t89;
            } else {
                gm_l6 = ((uint8_t)0ULL);
            }
            {
                {
                    uint8_t t90 = gm_l5;
                    uint8_t t91 = gm_f_is_hex_digit_9lads51(t90);
                    if (!t91) {
                        goto gm_lb17;
                    }
                    uint8_t t92 = gm_l6;
                    uint8_t t93 = gm_f_is_hex_digit_9lads51(t92);
                    if (!t93) {
                        goto gm_lb17;
                    }
                    void * t94 = gm_l0;
                    void * t95 = gm_l0;
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)t95) + 24));
                    uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)2ULL), &r97);
                    if (o98) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 340, 17);
                    uint64_t t99 = r97;
                    GM_ST(uint64_t, (((uint8_t *)t94) + 24), t99);
                    uint8_t t100 = gm_l5;
                    uint32_t t101 = gm_f_digit_value_8ogbrqp(t100);
                    uint32_t r102; bool o103 = __builtin_mul_overflow(t101, ((uint32_t)16ULL), &r102);
                    if (o103) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t104 = r102;
                    uint8_t t105 = gm_l6;
                    uint32_t t106 = gm_f_digit_value_8ogbrqp(t105);
                    uint32_t r107; bool o108 = __builtin_add_overflow(t104, t106, &r107);
                    if (o108) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t109 = r107;
                    uint8_t t110 = (uint8_t)t109;
                    gm_tum2strs1ckr2 t111;
                    GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                    GM_ST(uint8_t, (uint8_t *)&t111 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 6, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 4), t110);
                    gm_ts06tb4mldv43 t112;
                    GM_ST(uint8_t, (uint8_t *)&t112 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t112 + 10, 0);
                    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t112), t111);
                    ((uint8_t *)&t112)[8] = 1;
                    F.ret = t112;
                    goto gm_fret;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                for (;;) {
                    void * t113 = gm_l0;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                    uint64_t t115 = gm_l1;
                    uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)4ULL), &r116);
                    if (o117) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 28);
                    uint64_t t118 = r116;
                    uint8_t t119 = (t114 < t118);
                    if (!t119) {
                        goto gm_lb18;
                    }
                    void * t120 = gm_l0;
                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                    void * t122 = gm_l0;
                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t122) + 8) + 8));
                    uint8_t t124 = (t121 < t123);
                    if (!t124) {
                        goto gm_lb18;
                    }
                    void * t125 = gm_l0;
                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 8));
                    uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 8) + 8));
                    void * t128 = gm_l0;
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                    if ((uintptr_t)t129 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t129, t127, gm_srct4c97p4hek1p, 343, 82);
                    uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t129 * 1));
                    uint8_t t131 = gm_f_is_hex_digit_9lads51(t130);
                    if (!t131) {
                        goto gm_lb18;
                    }
                    {
                        void * t132 = gm_l0;
                        void * t133 = gm_l0;
                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t133) + 24));
                        uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)1ULL), &r135);
                        if (o136) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 100);
                        uint64_t t137 = r135;
                        GM_ST(uint64_t, (((uint8_t *)t132) + 24), t137);
                    }
gm_lb20:;
                }
            }
gm_lb18:;
            void * t138 = gm_l0;
            uint64_t t139 = gm_l1;
            void * t140 = gm_l0;
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 24));
            gm_b16_8 t142;
            GM_ST(void *, (uint8_t *)&t142, (void *)(gm_smit2phoauonm));
            GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(60));
            gm_b0_1 t143 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t138, t139, t141, t142);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t144;
            memset(&t144, 0, sizeof t144);
            gm_l9 = t144;
            goto gm_lb14;
        }
gm_lb15:;
        {
            uint8_t t145 = gm_l2;
            uint8_t t146 = ((t145 == ((uint8_t)117ULL)));
            if (!t146) {
                goto gm_lb21;
            }
            void * t147 = gm_l0;
            void * t148 = gm_l0;
            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t148) + 24));
            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
            if (o151) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 348, 13);
            uint64_t t152 = r150;
            GM_ST(uint64_t, (((uint8_t *)t147) + 24), t152);
            void * t153 = gm_l0;
            uint64_t t154 = gm_l1;
            gm_ts06tb4mldv43 t155 = gm_f_lex_unicode_escape_ns81oou_s3ehn79((void *)NULL, cx, NULL, t153, t154);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t155;
            goto gm_lb14;
        }
gm_lb21:;
        {
            {
                {
                    uint8_t t156 = gm_l2;
                    uint8_t t157 = ((t156 == ((uint8_t)10ULL)));
                    if (!t157) {
                        goto gm_lb24;
                    }
                    goto gm_lb23;
                }
gm_lb24:;
                {
                    uint8_t t158 = gm_l2;
                    uint8_t t159 = ((t158 == ((uint8_t)13ULL)));
                    if (!t159) {
                        goto gm_lb25;
                    }
                    goto gm_lb23;
                }
gm_lb25:;
                goto gm_lb22;
            }
gm_lb23:;
            gm_ts06tb4mldv43 t160;
            memset(&t160, 0, sizeof t160);
            gm_l9 = t160;
            goto gm_lb14;
        }
gm_lb22:;
        {
            void * t161 = gm_l0;
            gm_tb31k5l794t7p t162 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t161));
            gm_l7 = t162;
            void * t163 = gm_l0;
            void * t164 = gm_l0;
            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t164) + 24));
            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t r167; bool o168 = __builtin_add_overflow(t165, t166, &r167);
            if (o168) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 354, 13);
            uint64_t t169 = r167;
            GM_ST(uint64_t, (((uint8_t *)t163) + 24), t169);
            void * t170 = gm_l0;
            uint64_t t171 = gm_l1;
            void * t172 = gm_l0;
            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t172) + 24));
            void * t174 = gm_l0;
            void * t175 = GM_LD(void *, (((uint8_t *)t174) + 8));
            uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 8) + 8));
            uint64_t t177 = gm_l1;
            uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
            if (o179) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 355, 86);
            uint64_t t180 = r178;
            void * t181 = gm_l0;
            uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t181) + 24));
            uint64_t t183 = (uintptr_t)t180;
            uint64_t t184 = (uintptr_t)t182;
            if (t183 > t184 || t184 > (uintptr_t)t176) gm_trap_slice(t183, t184, t176, gm_srct4c97p4hek1p, 355, 79);
            uint64_t t185 = ((uintptr_t)t182) - (uintptr_t)t180;
            gm_b16_8 t186;
            GM_ST(void *, (uint8_t *)&t186, (void *)(((uint8_t *)t175 + (uintptr_t)t180 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(t185));
            gm_tnpifv20irnph t187;
            GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t186);
            gm_b16_8 t188 = gm_f_format_eue6enu_s3ehn79((void *)NULL, cx, NULL, t187);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
            gm_b0_1 t190 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t170, t171, t173, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t191;
            memset(&t191, 0, sizeof t191);
            gm_l9 = t191;
            goto gm_lb14;
        }
gm_lb26:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 334, 5);
    }
gm_lb14:;
    gm_ts06tb4mldv43 t192 = gm_l9;
    F.ret = t192;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_escape_7pnp2v0 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* b */
    gm_tqs5p4n2tq19v gm_l3; /* simple */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* hi */
    uint8_t gm_l6; /* low */
    gm_tb31k5l794t7p gm_l7; /* c */
    GM_STACK_CHECK(&F, 913u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l8;
    gm_ts06tb4mldv43 gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    void * t28 = gm_l0;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 24));
    gm_l1 = t29;
    void * t30 = gm_l0;
    void * t31 = gm_l0;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 320, 5);
    uint64_t t35 = r33;
    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    void * t36 = gm_l0;
    gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
    gm_l8 = t37;
    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
    if (t38) {
        uint8_t t39 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
        gm_l2 = t39;
    } else {
        gm_ts06tb4mldv43 t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    {
        {
            uint8_t t41 = gm_l2;
            uint8_t t42 = ((t41 == ((uint8_t)110ULL)));
            if (!t42) {
                goto gm_lb2;
            }
            gm_tqs5p4n2tq19v t43;
            GM_ST(uint8_t, ((uint8_t *)&t43), ((uint8_t)10ULL));
            ((uint8_t *)&t43)[1] = 1;
            gm_l3 = t43;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t44 = gm_l2;
            uint8_t t45 = ((t44 == ((uint8_t)114ULL)));
            if (!t45) {
                goto gm_lb3;
            }
            gm_tqs5p4n2tq19v t46;
            GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)13ULL));
            ((uint8_t *)&t46)[1] = 1;
            gm_l3 = t46;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t47 = gm_l2;
            uint8_t t48 = ((t47 == ((uint8_t)116ULL)));
            if (!t48) {
                goto gm_lb4;
            }
            gm_tqs5p4n2tq19v t49;
            GM_ST(uint8_t, ((uint8_t *)&t49), ((uint8_t)9ULL));
            ((uint8_t *)&t49)[1] = 1;
            gm_l3 = t49;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t50 = gm_l2;
            uint8_t t51 = ((t50 == ((uint8_t)48ULL)));
            if (!t51) {
                goto gm_lb5;
            }
            gm_tqs5p4n2tq19v t52;
            GM_ST(uint8_t, ((uint8_t *)&t52), ((uint8_t)0ULL));
            ((uint8_t *)&t52)[1] = 1;
            gm_l3 = t52;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t53 = gm_l2;
                    uint8_t t54 = ((t53 == ((uint8_t)92ULL)));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t55 = gm_l2;
                    uint8_t t56 = ((t55 == ((uint8_t)34ULL)));
                    if (!t56) {
                        goto gm_lb9;
                    }
                    goto gm_lb7;
                }
gm_lb9:;
                {
                    uint8_t t57 = gm_l2;
                    uint8_t t58 = ((t57 == ((uint8_t)39ULL)));
                    if (!t58) {
                        goto gm_lb10;
                    }
                    goto gm_lb7;
                }
gm_lb10:;
                goto gm_lb6;
            }
gm_lb7:;
            uint8_t t59 = gm_l2;
            gm_tqs5p4n2tq19v t60;
            GM_ST(uint8_t, ((uint8_t *)&t60), t59);
            ((uint8_t *)&t60)[1] = 1;
            gm_l3 = t60;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_tqs5p4n2tq19v t61;
            memset(&t61, 0, sizeof t61);
            gm_l3 = t61;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 322, 19);
    }
gm_lb1:;
    {
        {
            uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t62) {
                goto gm_lb13;
            }
            uint8_t t63 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l4 = t63;
            void * t64 = gm_l0;
            void * t65 = gm_l0;
            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t65) + 24));
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            if (o68) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 331, 9);
            uint64_t t69 = r67;
            GM_ST(uint64_t, (((uint8_t *)t64) + 24), t69);
            uint8_t t70 = gm_l4;
            uint32_t t71 = (uint32_t)t70;
            gm_tum2strs1ckr2 t72;
            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t72 + 4), t71);
            gm_ts06tb4mldv43 t73;
            GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
            GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t73), t72);
            ((uint8_t *)&t73)[8] = 1;
            F.ret = t73;
            goto gm_fret;
        }
gm_lb13:;
    }
gm_lb12:;
    {
        {
            uint8_t t74 = gm_l2;
            uint8_t t75 = ((t74 == ((uint8_t)120ULL)));
            if (!t75) {
                goto gm_lb15;
            }
            void * t76 = gm_l0;
            void * t77 = gm_l0;
            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 24));
            uint64_t r79; bool o80 = __builtin_add_overflow(t78, ((uint64_t)1ULL), &r79);
            if (o80) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 336, 13);
            uint64_t t81 = r79;
            GM_ST(uint64_t, (((uint8_t *)t76) + 24), t81);
            void * t82 = gm_l0;
            gm_tqs5p4n2tq19v t83 = gm_f_peek_72bostn(t82);
            gm_l10 = t83;
            uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
            if (t84) {
                uint8_t t85 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                gm_l5 = t85;
            } else {
                gm_l5 = ((uint8_t)0ULL);
            }
            void * t86 = gm_l0;
            gm_tqs5p4n2tq19v t87 = gm_f_peek_at_74p8lkq(t86, ((uint64_t)1ULL));
            gm_l11 = t87;
            uint8_t t88 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t88) {
                uint8_t t89 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
                gm_l6 = t89;
            } else {
                gm_l6 = ((uint8_t)0ULL);
            }
            {
                {
                    uint8_t t90 = gm_l5;
                    uint8_t t91 = gm_f_is_hex_digit_9lads51(t90);
                    if (!t91) {
                        goto gm_lb17;
                    }
                    uint8_t t92 = gm_l6;
                    uint8_t t93 = gm_f_is_hex_digit_9lads51(t92);
                    if (!t93) {
                        goto gm_lb17;
                    }
                    void * t94 = gm_l0;
                    void * t95 = gm_l0;
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)t95) + 24));
                    uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)2ULL), &r97);
                    if (o98) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 340, 17);
                    uint64_t t99 = r97;
                    GM_ST(uint64_t, (((uint8_t *)t94) + 24), t99);
                    uint8_t t100 = gm_l5;
                    uint32_t t101 = gm_f_digit_value_8ogbrqp(t100);
                    uint32_t r102; bool o103 = __builtin_mul_overflow(t101, ((uint32_t)16ULL), &r102);
                    if (o103) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t104 = r102;
                    uint8_t t105 = gm_l6;
                    uint32_t t106 = gm_f_digit_value_8ogbrqp(t105);
                    uint32_t r107; bool o108 = __builtin_add_overflow(t104, t106, &r107);
                    if (o108) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t109 = r107;
                    uint8_t t110 = (uint8_t)t109;
                    gm_tum2strs1ckr2 t111;
                    GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                    GM_ST(uint8_t, (uint8_t *)&t111 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 6, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 4), t110);
                    gm_ts06tb4mldv43 t112;
                    GM_ST(uint8_t, (uint8_t *)&t112 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t112 + 10, 0);
                    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t112), t111);
                    ((uint8_t *)&t112)[8] = 1;
                    F.ret = t112;
                    goto gm_fret;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                for (;;) {
                    void * t113 = gm_l0;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                    uint64_t t115 = gm_l1;
                    uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)4ULL), &r116);
                    if (o117) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 28);
                    uint64_t t118 = r116;
                    uint8_t t119 = (t114 < t118);
                    if (!t119) {
                        goto gm_lb18;
                    }
                    void * t120 = gm_l0;
                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                    void * t122 = gm_l0;
                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t122) + 8) + 8));
                    uint8_t t124 = (t121 < t123);
                    if (!t124) {
                        goto gm_lb18;
                    }
                    void * t125 = gm_l0;
                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 8));
                    uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 8) + 8));
                    void * t128 = gm_l0;
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                    if ((uintptr_t)t129 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t129, t127, gm_srct4c97p4hek1p, 343, 82);
                    uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t129 * 1));
                    uint8_t t131 = gm_f_is_hex_digit_9lads51(t130);
                    if (!t131) {
                        goto gm_lb18;
                    }
                    {
                        void * t132 = gm_l0;
                        void * t133 = gm_l0;
                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t133) + 24));
                        uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)1ULL), &r135);
                        if (o136) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 100);
                        uint64_t t137 = r135;
                        GM_ST(uint64_t, (((uint8_t *)t132) + 24), t137);
                    }
gm_lb20:;
                }
            }
gm_lb18:;
            void * t138 = gm_l0;
            uint64_t t139 = gm_l1;
            void * t140 = gm_l0;
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 24));
            gm_b16_8 t142;
            GM_ST(void *, (uint8_t *)&t142, (void *)(gm_smit2phoauonm));
            GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(60));
            gm_b0_1 t143 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t138, t139, t141, t142);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t144;
            memset(&t144, 0, sizeof t144);
            gm_l9 = t144;
            goto gm_lb14;
        }
gm_lb15:;
        {
            uint8_t t145 = gm_l2;
            uint8_t t146 = ((t145 == ((uint8_t)117ULL)));
            if (!t146) {
                goto gm_lb21;
            }
            void * t147 = gm_l0;
            void * t148 = gm_l0;
            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t148) + 24));
            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
            if (o151) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 348, 13);
            uint64_t t152 = r150;
            GM_ST(uint64_t, (((uint8_t *)t147) + 24), t152);
            void * t153 = gm_l0;
            uint64_t t154 = gm_l1;
            gm_ts06tb4mldv43 t155 = gm_f_lex_unicode_escape_ns81oou_s8bq5vr((void *)NULL, cx, NULL, t153, t154);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t155;
            goto gm_lb14;
        }
gm_lb21:;
        {
            {
                {
                    uint8_t t156 = gm_l2;
                    uint8_t t157 = ((t156 == ((uint8_t)10ULL)));
                    if (!t157) {
                        goto gm_lb24;
                    }
                    goto gm_lb23;
                }
gm_lb24:;
                {
                    uint8_t t158 = gm_l2;
                    uint8_t t159 = ((t158 == ((uint8_t)13ULL)));
                    if (!t159) {
                        goto gm_lb25;
                    }
                    goto gm_lb23;
                }
gm_lb25:;
                goto gm_lb22;
            }
gm_lb23:;
            gm_ts06tb4mldv43 t160;
            memset(&t160, 0, sizeof t160);
            gm_l9 = t160;
            goto gm_lb14;
        }
gm_lb22:;
        {
            void * t161 = gm_l0;
            gm_tb31k5l794t7p t162 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t161));
            gm_l7 = t162;
            void * t163 = gm_l0;
            void * t164 = gm_l0;
            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t164) + 24));
            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t r167; bool o168 = __builtin_add_overflow(t165, t166, &r167);
            if (o168) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 354, 13);
            uint64_t t169 = r167;
            GM_ST(uint64_t, (((uint8_t *)t163) + 24), t169);
            void * t170 = gm_l0;
            uint64_t t171 = gm_l1;
            void * t172 = gm_l0;
            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t172) + 24));
            void * t174 = gm_l0;
            void * t175 = GM_LD(void *, (((uint8_t *)t174) + 8));
            uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 8) + 8));
            uint64_t t177 = gm_l1;
            uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
            if (o179) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 355, 86);
            uint64_t t180 = r178;
            void * t181 = gm_l0;
            uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t181) + 24));
            uint64_t t183 = (uintptr_t)t180;
            uint64_t t184 = (uintptr_t)t182;
            if (t183 > t184 || t184 > (uintptr_t)t176) gm_trap_slice(t183, t184, t176, gm_srct4c97p4hek1p, 355, 79);
            uint64_t t185 = ((uintptr_t)t182) - (uintptr_t)t180;
            gm_b16_8 t186;
            GM_ST(void *, (uint8_t *)&t186, (void *)(((uint8_t *)t175 + (uintptr_t)t180 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(t185));
            gm_tnpifv20irnph t187;
            GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t186);
            gm_b16_8 t188 = gm_f_format_eue6enu_s8bq5vr((void *)NULL, cx, NULL, t187);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
            gm_b0_1 t190 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t170, t171, t173, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t191;
            memset(&t191, 0, sizeof t191);
            gm_l9 = t191;
            goto gm_lb14;
        }
gm_lb26:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 334, 5);
    }
gm_lb14:;
    gm_ts06tb4mldv43 t192 = gm_l9;
    F.ret = t192;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_escape_7pnp2v0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_escape_7pnp2v0 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint8_t gm_l2; /* b */
    gm_tqs5p4n2tq19v gm_l3; /* simple */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* hi */
    uint8_t gm_l6; /* low */
    gm_tb31k5l794t7p gm_l7; /* c */
    GM_STACK_CHECK(&F, 913u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l8;
    gm_ts06tb4mldv43 gm_l9;
    gm_tqs5p4n2tq19v gm_l10;
    gm_tqs5p4n2tq19v gm_l11;
    void * t28 = gm_l0;
    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t28) + 24));
    gm_l1 = t29;
    void * t30 = gm_l0;
    void * t31 = gm_l0;
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 320, 5);
    uint64_t t35 = r33;
    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    void * t36 = gm_l0;
    gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
    gm_l8 = t37;
    uint8_t t38 = (uint8_t)((((uint8_t *)&gm_l8))[1] != 0);
    if (t38) {
        uint8_t t39 = GM_LD(uint8_t, ((uint8_t *)&gm_l8));
        gm_l2 = t39;
    } else {
        gm_ts06tb4mldv43 t40;
        memset(&t40, 0, sizeof t40);
        F.ret = t40;
        goto gm_fret;
    }
    {
        {
            uint8_t t41 = gm_l2;
            uint8_t t42 = ((t41 == ((uint8_t)110ULL)));
            if (!t42) {
                goto gm_lb2;
            }
            gm_tqs5p4n2tq19v t43;
            GM_ST(uint8_t, ((uint8_t *)&t43), ((uint8_t)10ULL));
            ((uint8_t *)&t43)[1] = 1;
            gm_l3 = t43;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t44 = gm_l2;
            uint8_t t45 = ((t44 == ((uint8_t)114ULL)));
            if (!t45) {
                goto gm_lb3;
            }
            gm_tqs5p4n2tq19v t46;
            GM_ST(uint8_t, ((uint8_t *)&t46), ((uint8_t)13ULL));
            ((uint8_t *)&t46)[1] = 1;
            gm_l3 = t46;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t47 = gm_l2;
            uint8_t t48 = ((t47 == ((uint8_t)116ULL)));
            if (!t48) {
                goto gm_lb4;
            }
            gm_tqs5p4n2tq19v t49;
            GM_ST(uint8_t, ((uint8_t *)&t49), ((uint8_t)9ULL));
            ((uint8_t *)&t49)[1] = 1;
            gm_l3 = t49;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t50 = gm_l2;
            uint8_t t51 = ((t50 == ((uint8_t)48ULL)));
            if (!t51) {
                goto gm_lb5;
            }
            gm_tqs5p4n2tq19v t52;
            GM_ST(uint8_t, ((uint8_t *)&t52), ((uint8_t)0ULL));
            ((uint8_t *)&t52)[1] = 1;
            gm_l3 = t52;
            goto gm_lb1;
        }
gm_lb5:;
        {
            {
                {
                    uint8_t t53 = gm_l2;
                    uint8_t t54 = ((t53 == ((uint8_t)92ULL)));
                    if (!t54) {
                        goto gm_lb8;
                    }
                    goto gm_lb7;
                }
gm_lb8:;
                {
                    uint8_t t55 = gm_l2;
                    uint8_t t56 = ((t55 == ((uint8_t)34ULL)));
                    if (!t56) {
                        goto gm_lb9;
                    }
                    goto gm_lb7;
                }
gm_lb9:;
                {
                    uint8_t t57 = gm_l2;
                    uint8_t t58 = ((t57 == ((uint8_t)39ULL)));
                    if (!t58) {
                        goto gm_lb10;
                    }
                    goto gm_lb7;
                }
gm_lb10:;
                goto gm_lb6;
            }
gm_lb7:;
            uint8_t t59 = gm_l2;
            gm_tqs5p4n2tq19v t60;
            GM_ST(uint8_t, ((uint8_t *)&t60), t59);
            ((uint8_t *)&t60)[1] = 1;
            gm_l3 = t60;
            goto gm_lb1;
        }
gm_lb6:;
        {
            gm_tqs5p4n2tq19v t61;
            memset(&t61, 0, sizeof t61);
            gm_l3 = t61;
            goto gm_lb1;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 322, 19);
    }
gm_lb1:;
    {
        {
            uint8_t t62 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t62) {
                goto gm_lb13;
            }
            uint8_t t63 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l4 = t63;
            void * t64 = gm_l0;
            void * t65 = gm_l0;
            uint64_t t66 = GM_LD(uint64_t, (((uint8_t *)t65) + 24));
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            if (o68) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 331, 9);
            uint64_t t69 = r67;
            GM_ST(uint64_t, (((uint8_t *)t64) + 24), t69);
            uint8_t t70 = gm_l4;
            uint32_t t71 = (uint32_t)t70;
            gm_tum2strs1ckr2 t72;
            GM_ST(uint8_t, (uint8_t *)&t72 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t72 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t72 + 4), t71);
            gm_ts06tb4mldv43 t73;
            GM_ST(uint8_t, (uint8_t *)&t73 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t73 + 10, 0);
            GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t73), t72);
            ((uint8_t *)&t73)[8] = 1;
            F.ret = t73;
            goto gm_fret;
        }
gm_lb13:;
    }
gm_lb12:;
    {
        {
            uint8_t t74 = gm_l2;
            uint8_t t75 = ((t74 == ((uint8_t)120ULL)));
            if (!t75) {
                goto gm_lb15;
            }
            void * t76 = gm_l0;
            void * t77 = gm_l0;
            uint64_t t78 = GM_LD(uint64_t, (((uint8_t *)t77) + 24));
            uint64_t r79; bool o80 = __builtin_add_overflow(t78, ((uint64_t)1ULL), &r79);
            if (o80) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 336, 13);
            uint64_t t81 = r79;
            GM_ST(uint64_t, (((uint8_t *)t76) + 24), t81);
            void * t82 = gm_l0;
            gm_tqs5p4n2tq19v t83 = gm_f_peek_72bostn(t82);
            gm_l10 = t83;
            uint8_t t84 = (uint8_t)((((uint8_t *)&gm_l10))[1] != 0);
            if (t84) {
                uint8_t t85 = GM_LD(uint8_t, ((uint8_t *)&gm_l10));
                gm_l5 = t85;
            } else {
                gm_l5 = ((uint8_t)0ULL);
            }
            void * t86 = gm_l0;
            gm_tqs5p4n2tq19v t87 = gm_f_peek_at_74p8lkq(t86, ((uint64_t)1ULL));
            gm_l11 = t87;
            uint8_t t88 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (t88) {
                uint8_t t89 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
                gm_l6 = t89;
            } else {
                gm_l6 = ((uint8_t)0ULL);
            }
            {
                {
                    uint8_t t90 = gm_l5;
                    uint8_t t91 = gm_f_is_hex_digit_9lads51(t90);
                    if (!t91) {
                        goto gm_lb17;
                    }
                    uint8_t t92 = gm_l6;
                    uint8_t t93 = gm_f_is_hex_digit_9lads51(t92);
                    if (!t93) {
                        goto gm_lb17;
                    }
                    void * t94 = gm_l0;
                    void * t95 = gm_l0;
                    uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)t95) + 24));
                    uint64_t r97; bool o98 = __builtin_add_overflow(t96, ((uint64_t)2ULL), &r97);
                    if (o98) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 340, 17);
                    uint64_t t99 = r97;
                    GM_ST(uint64_t, (((uint8_t *)t94) + 24), t99);
                    uint8_t t100 = gm_l5;
                    uint32_t t101 = gm_f_digit_value_8ogbrqp(t100);
                    uint32_t r102; bool o103 = __builtin_mul_overflow(t101, ((uint32_t)16ULL), &r102);
                    if (o103) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t104 = r102;
                    uint8_t t105 = gm_l6;
                    uint32_t t106 = gm_f_digit_value_8ogbrqp(t105);
                    uint32_t r107; bool o108 = __builtin_add_overflow(t104, t106, &r107);
                    if (o108) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 341, 31);
                    uint32_t t109 = r107;
                    uint8_t t110 = (uint8_t)t109;
                    gm_tum2strs1ckr2 t111;
                    GM_ST(uint8_t, (uint8_t *)&t111 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 2, 0);
                    GM_ST(uint8_t, (uint8_t *)&t111 + 5, 0);
                    GM_ST(uint16_t, (uint8_t *)&t111 + 6, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 0), ((uint8_t)1ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t111 + 4), t110);
                    gm_ts06tb4mldv43 t112;
                    GM_ST(uint8_t, (uint8_t *)&t112 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t112 + 10, 0);
                    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t112), t111);
                    ((uint8_t *)&t112)[8] = 1;
                    F.ret = t112;
                    goto gm_fret;
                }
gm_lb17:;
            }
gm_lb16:;
            {
                for (;;) {
                    void * t113 = gm_l0;
                    uint64_t t114 = GM_LD(uint64_t, (((uint8_t *)t113) + 24));
                    uint64_t t115 = gm_l1;
                    uint64_t r116; bool o117 = __builtin_add_overflow(t115, ((uint64_t)4ULL), &r116);
                    if (o117) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 28);
                    uint64_t t118 = r116;
                    uint8_t t119 = (t114 < t118);
                    if (!t119) {
                        goto gm_lb18;
                    }
                    void * t120 = gm_l0;
                    uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                    void * t122 = gm_l0;
                    uint64_t t123 = GM_LD(uint64_t, ((((uint8_t *)t122) + 8) + 8));
                    uint8_t t124 = (t121 < t123);
                    if (!t124) {
                        goto gm_lb18;
                    }
                    void * t125 = gm_l0;
                    void * t126 = GM_LD(void *, (((uint8_t *)t125) + 8));
                    uint64_t t127 = GM_LD(uint64_t, ((((uint8_t *)t125) + 8) + 8));
                    void * t128 = gm_l0;
                    uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                    if ((uintptr_t)t129 >= (uintptr_t)(t127)) gm_trap_index((uintptr_t)t129, t127, gm_srct4c97p4hek1p, 343, 82);
                    uint8_t t130 = GM_LD(uint8_t, (((uint8_t *)t126) + (uintptr_t)t129 * 1));
                    uint8_t t131 = gm_f_is_hex_digit_9lads51(t130);
                    if (!t131) {
                        goto gm_lb18;
                    }
                    {
                        void * t132 = gm_l0;
                        void * t133 = gm_l0;
                        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)t133) + 24));
                        uint64_t r135; bool o136 = __builtin_add_overflow(t134, ((uint64_t)1ULL), &r135);
                        if (o136) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 343, 100);
                        uint64_t t137 = r135;
                        GM_ST(uint64_t, (((uint8_t *)t132) + 24), t137);
                    }
gm_lb20:;
                }
            }
gm_lb18:;
            void * t138 = gm_l0;
            uint64_t t139 = gm_l1;
            void * t140 = gm_l0;
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 24));
            gm_b16_8 t142;
            GM_ST(void *, (uint8_t *)&t142, (void *)(gm_smit2phoauonm));
            GM_ST(uintptr_t, (uint8_t *)&t142 + 8, (uintptr_t)(60));
            gm_b0_1 t143 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t138, t139, t141, t142);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t144;
            memset(&t144, 0, sizeof t144);
            gm_l9 = t144;
            goto gm_lb14;
        }
gm_lb15:;
        {
            uint8_t t145 = gm_l2;
            uint8_t t146 = ((t145 == ((uint8_t)117ULL)));
            if (!t146) {
                goto gm_lb21;
            }
            void * t147 = gm_l0;
            void * t148 = gm_l0;
            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)t148) + 24));
            uint64_t r150; bool o151 = __builtin_add_overflow(t149, ((uint64_t)1ULL), &r150);
            if (o151) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 348, 13);
            uint64_t t152 = r150;
            GM_ST(uint64_t, (((uint8_t *)t147) + 24), t152);
            void * t153 = gm_l0;
            uint64_t t154 = gm_l1;
            gm_ts06tb4mldv43 t155 = gm_f_lex_unicode_escape_ns81oou_sso7d0d((void *)NULL, cx, NULL, t153, t154);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t155;
            goto gm_lb14;
        }
gm_lb21:;
        {
            {
                {
                    uint8_t t156 = gm_l2;
                    uint8_t t157 = ((t156 == ((uint8_t)10ULL)));
                    if (!t157) {
                        goto gm_lb24;
                    }
                    goto gm_lb23;
                }
gm_lb24:;
                {
                    uint8_t t158 = gm_l2;
                    uint8_t t159 = ((t158 == ((uint8_t)13ULL)));
                    if (!t159) {
                        goto gm_lb25;
                    }
                    goto gm_lb23;
                }
gm_lb25:;
                goto gm_lb22;
            }
gm_lb23:;
            gm_ts06tb4mldv43 t160;
            memset(&t160, 0, sizeof t160);
            gm_l9 = t160;
            goto gm_lb14;
        }
gm_lb22:;
        {
            void * t161 = gm_l0;
            gm_tb31k5l794t7p t162 = GM_CONV(gm_tb31k5l794t7p, gm_f_current_char_ctktsl2(t161));
            gm_l7 = t162;
            void * t163 = gm_l0;
            void * t164 = gm_l0;
            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)t164) + 24));
            uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t r167; bool o168 = __builtin_add_overflow(t165, t166, &r167);
            if (o168) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 354, 13);
            uint64_t t169 = r167;
            GM_ST(uint64_t, (((uint8_t *)t163) + 24), t169);
            void * t170 = gm_l0;
            uint64_t t171 = gm_l1;
            void * t172 = gm_l0;
            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)t172) + 24));
            void * t174 = gm_l0;
            void * t175 = GM_LD(void *, (((uint8_t *)t174) + 8));
            uint64_t t176 = GM_LD(uint64_t, ((((uint8_t *)t174) + 8) + 8));
            uint64_t t177 = gm_l1;
            uint64_t r178; bool o179 = __builtin_add_overflow(t177, ((uint64_t)1ULL), &r178);
            if (o179) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 355, 86);
            uint64_t t180 = r178;
            void * t181 = gm_l0;
            uint64_t t182 = GM_LD(uint64_t, (((uint8_t *)t181) + 24));
            uint64_t t183 = (uintptr_t)t180;
            uint64_t t184 = (uintptr_t)t182;
            if (t183 > t184 || t184 > (uintptr_t)t176) gm_trap_slice(t183, t184, t176, gm_srct4c97p4hek1p, 355, 79);
            uint64_t t185 = ((uintptr_t)t182) - (uintptr_t)t180;
            gm_b16_8 t186;
            GM_ST(void *, (uint8_t *)&t186, (void *)(((uint8_t *)t175 + (uintptr_t)t180 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t186 + 8, (uintptr_t)(t185));
            gm_tnpifv20irnph t187;
            GM_ST(gm_b16_8, ((uint8_t *)&t187 + 0), t186);
            gm_b16_8 t188 = gm_f_format_eue6enu_sso7d0d((void *)NULL, cx, NULL, t187);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&t188));
            gm_b0_1 t190 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t170, t171, t173, t189);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_ts06tb4mldv43 t191;
            memset(&t191, 0, sizeof t191);
            gm_l9 = t191;
            goto gm_lb14;
        }
gm_lb26:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 334, 5);
    }
gm_lb14:;
    gm_ts06tb4mldv43 t192 = gm_l9;
    F.ret = t192;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_field_index_pf905g6 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 482u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t7 = gm_l0;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 24));
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t8 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 24));
            if ((uintptr_t)t16 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t16, t14, gm_srct4c97p4hek1p, 144, 50);
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t16 * 1));
            uint8_t t18 = gm_f_is_digit_2hoggnj(t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = gm_l0;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
                uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 144, 68);
                uint64_t t24 = r22;
                GM_ST(uint64_t, (((uint8_t *)t19) + 24), t24);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
            uint64_t t27 = gm_l1;
            uint64_t x30 = t26;
            uint64_t r28 = (uint64_t)(x30 - t27); bool o29 = r28 > x30;
            if (o29) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 145, 8);
            uint64_t t31 = r28;
            uint8_t t32 = (t31 > ((uint64_t)1ULL));
            if (!t32) {
                goto gm_lb5;
            }
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
            uint64_t t36 = gm_l1;
            if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srct4c97p4hek1p, 145, 28);
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t36 * 1));
            uint8_t t38 = ((t37 == ((uint8_t)48ULL)));
            if (!t38) {
                goto gm_lb5;
            }
            void * t39 = gm_l0;
            uint64_t t40 = gm_l1;
            void * t41 = gm_l0;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 24));
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sqj9769nr8pm0));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(47));
            gm_b0_1 t44 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t39, t40, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t45 = gm_l0;
        uint64_t t46 = gm_l1;
        void * t47 = gm_l0;
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
        gm_t2lqu8jsj511d t49;
        GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t46);
        GM_ST(uint64_t, ((uint8_t *)&t49 + 8), t48);
        gm_f_int_value_cnmrbr4((void *)&F.l2, (void *)NULL, cx, NULL, t45, t49, ((uint32_t)10ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t50 = gm_l0;
        gm_t46lmulm8gaj3 t51;
        memset(&t51, 0, sizeof t51);
        gm_tbil905j7kv47 t52 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l2));
        gm_t4deu3b7rqgg6 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t53 + 0), t52);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t53 + 48), t51);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 60), ((uint8_t)0));
        void * t54 = gm_f_new_q1fs5ps((void *)NULL, cx, NULL, &t53, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfja0m90lj4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t55 = gm_l1;
        void * t56 = gm_l0;
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 24));
        gm_t3fcbuehh3bs2 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t58 + 8), t54);
        gm_b0_1 t59 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t50, &t58, t55, t57);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_field_index_pf905g6 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 482u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t7 = gm_l0;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 24));
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t8 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 24));
            if ((uintptr_t)t16 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t16, t14, gm_srct4c97p4hek1p, 144, 50);
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t16 * 1));
            uint8_t t18 = gm_f_is_digit_2hoggnj(t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = gm_l0;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
                uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 144, 68);
                uint64_t t24 = r22;
                GM_ST(uint64_t, (((uint8_t *)t19) + 24), t24);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
            uint64_t t27 = gm_l1;
            uint64_t x30 = t26;
            uint64_t r28 = (uint64_t)(x30 - t27); bool o29 = r28 > x30;
            if (o29) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 145, 8);
            uint64_t t31 = r28;
            uint8_t t32 = (t31 > ((uint64_t)1ULL));
            if (!t32) {
                goto gm_lb5;
            }
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
            uint64_t t36 = gm_l1;
            if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srct4c97p4hek1p, 145, 28);
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t36 * 1));
            uint8_t t38 = ((t37 == ((uint8_t)48ULL)));
            if (!t38) {
                goto gm_lb5;
            }
            void * t39 = gm_l0;
            uint64_t t40 = gm_l1;
            void * t41 = gm_l0;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 24));
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sqj9769nr8pm0));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(47));
            gm_b0_1 t44 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t39, t40, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t45 = gm_l0;
        uint64_t t46 = gm_l1;
        void * t47 = gm_l0;
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
        gm_t2lqu8jsj511d t49;
        GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t46);
        GM_ST(uint64_t, ((uint8_t *)&t49 + 8), t48);
        gm_f_int_value_cnmrbr4_s3ehn79((void *)&F.l2, (void *)NULL, cx, NULL, t45, t49, ((uint32_t)10ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t50 = gm_l0;
        gm_t46lmulm8gaj3 t51;
        memset(&t51, 0, sizeof t51);
        gm_tbil905j7kv47 t52 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l2));
        gm_t4deu3b7rqgg6 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t53 + 0), t52);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t53 + 48), t51);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 60), ((uint8_t)0));
        void * t54 = gm_f_new_q1fs5ps_s3ehn79((void *)NULL, cx, NULL, &t53, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfja0m90lj4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t55 = gm_l1;
        void * t56 = gm_l0;
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 24));
        gm_t3fcbuehh3bs2 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t58 + 8), t54);
        gm_b0_1 t59 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t50, &t58, t55, t57);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_field_index_pf905g6 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 482u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t7 = gm_l0;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 24));
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t8 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 24));
            if ((uintptr_t)t16 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t16, t14, gm_srct4c97p4hek1p, 144, 50);
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t16 * 1));
            uint8_t t18 = gm_f_is_digit_2hoggnj(t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = gm_l0;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
                uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 144, 68);
                uint64_t t24 = r22;
                GM_ST(uint64_t, (((uint8_t *)t19) + 24), t24);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
            uint64_t t27 = gm_l1;
            uint64_t x30 = t26;
            uint64_t r28 = (uint64_t)(x30 - t27); bool o29 = r28 > x30;
            if (o29) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 145, 8);
            uint64_t t31 = r28;
            uint8_t t32 = (t31 > ((uint64_t)1ULL));
            if (!t32) {
                goto gm_lb5;
            }
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
            uint64_t t36 = gm_l1;
            if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srct4c97p4hek1p, 145, 28);
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t36 * 1));
            uint8_t t38 = ((t37 == ((uint8_t)48ULL)));
            if (!t38) {
                goto gm_lb5;
            }
            void * t39 = gm_l0;
            uint64_t t40 = gm_l1;
            void * t41 = gm_l0;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 24));
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sqj9769nr8pm0));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(47));
            gm_b0_1 t44 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t39, t40, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t45 = gm_l0;
        uint64_t t46 = gm_l1;
        void * t47 = gm_l0;
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
        gm_t2lqu8jsj511d t49;
        GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t46);
        GM_ST(uint64_t, ((uint8_t *)&t49 + 8), t48);
        gm_f_int_value_cnmrbr4_s8bq5vr((void *)&F.l2, (void *)NULL, cx, NULL, t45, t49, ((uint32_t)10ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t50 = gm_l0;
        gm_t46lmulm8gaj3 t51;
        memset(&t51, 0, sizeof t51);
        gm_tbil905j7kv47 t52 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l2));
        gm_t4deu3b7rqgg6 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t53 + 0), t52);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t53 + 48), t51);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 60), ((uint8_t)0));
        void * t54 = gm_f_new_q1fs5ps_s8bq5vr((void *)NULL, cx, NULL, &t53, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfja0m90lj4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t55 = gm_l1;
        void * t56 = gm_l0;
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 24));
        gm_t3fcbuehh3bs2 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t58 + 8), t54);
        gm_b0_1 t59 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t50, &t58, t55, t57);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lex_field_index_pf905g6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_field_index_pf905g6 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 482u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        for (;;) {
            void * t7 = gm_l0;
            uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 24));
            void * t9 = gm_l0;
            uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 8) + 8));
            uint8_t t11 = (t8 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            void * t12 = gm_l0;
            void * t13 = GM_LD(void *, (((uint8_t *)t12) + 8));
            uint64_t t14 = GM_LD(uint64_t, ((((uint8_t *)t12) + 8) + 8));
            void * t15 = gm_l0;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)t15) + 24));
            if ((uintptr_t)t16 >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)t16, t14, gm_srct4c97p4hek1p, 144, 50);
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t16 * 1));
            uint8_t t18 = gm_f_is_digit_2hoggnj(t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = gm_l0;
                uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
                uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 144, 68);
                uint64_t t24 = r22;
                GM_ST(uint64_t, (((uint8_t *)t19) + 24), t24);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t25 = gm_l0;
            uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)t25) + 24));
            uint64_t t27 = gm_l1;
            uint64_t x30 = t26;
            uint64_t r28 = (uint64_t)(x30 - t27); bool o29 = r28 > x30;
            if (o29) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 145, 8);
            uint64_t t31 = r28;
            uint8_t t32 = (t31 > ((uint64_t)1ULL));
            if (!t32) {
                goto gm_lb5;
            }
            void * t33 = gm_l0;
            void * t34 = GM_LD(void *, (((uint8_t *)t33) + 8));
            uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 8) + 8));
            uint64_t t36 = gm_l1;
            if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srct4c97p4hek1p, 145, 28);
            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)t34) + (uintptr_t)t36 * 1));
            uint8_t t38 = ((t37 == ((uint8_t)48ULL)));
            if (!t38) {
                goto gm_lb5;
            }
            void * t39 = gm_l0;
            uint64_t t40 = gm_l1;
            void * t41 = gm_l0;
            uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)t41) + 24));
            gm_b16_8 t43;
            GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sqj9769nr8pm0));
            GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(47));
            gm_b0_1 t44 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t39, t40, t42, t43);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        void * t45 = gm_l0;
        uint64_t t46 = gm_l1;
        void * t47 = gm_l0;
        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
        gm_t2lqu8jsj511d t49;
        GM_ST(uint64_t, ((uint8_t *)&t49 + 0), t46);
        GM_ST(uint64_t, ((uint8_t *)&t49 + 8), t48);
        gm_f_int_value_cnmrbr4_sso7d0d((void *)&F.l2, (void *)NULL, cx, NULL, t45, t49, ((uint32_t)10ULL));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t50 = gm_l0;
        gm_t46lmulm8gaj3 t51;
        memset(&t51, 0, sizeof t51);
        gm_tbil905j7kv47 t52 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l2));
        gm_t4deu3b7rqgg6 t53;
        GM_ST(uint8_t, (uint8_t *)&t53 + 61, 0);
        GM_ST(uint16_t, (uint8_t *)&t53 + 62, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t53 + 0), t52);
        GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t53 + 48), t51);
        GM_ST(uint8_t, ((uint8_t *)&t53 + 60), ((uint8_t)0));
        void * t54 = gm_f_new_q1fs5ps_sso7d0d((void *)NULL, cx, NULL, &t53, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kfja0m90lj4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t55 = gm_l1;
        void * t56 = gm_l0;
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)t56) + 24));
        gm_t3fcbuehh3bs2 t58;
        GM_ST(uint8_t, (uint8_t *)&t58 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t58 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t58 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)3ULL));
        GM_ST(void *, ((uint8_t *)&t58 + 8), t54);
        gm_b0_1 t59 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t50, &t58, t55, t57);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_number_9j9sdfi F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* n */
    gm_th2lqbo77pvsc gm_l3; /* err */
    gm_th2lqbo77pvsc gm_l4; /* prefix_fix */
    uint32_t gm_l5; /* radix */
    uint8_t gm_l6; /* c */
    uint8_t gm_l7; /* lower */
    gm_b16_8 gm_l8; /* letter */
    gm_t2lqu8jsj511d gm_l9; /* int_part */
    gm_tc70a9dbbmgkg gm_l10; /* frac_part */
    gm_t913bb735pvt5 gm_l11; /* exp */
    uint8_t gm_l12; /* float_by_suffix */
    uint64_t gm_l13; /* at */
    uint8_t gm_l14; /* is_float */
    gm_b16_8 gm_l15; /* suffix */
    gm_t46lmulm8gaj3 gm_l16; /* int_sfx */
    gm_taari1s0m51a7 gm_l17; /* float_sfx */
    gm_b16_8 gm_l18; /* message */
    gm_tj2m9dbh1ekv6 gm_l19; /* s */
    gm_b16_8 gm_l20; /* message */
    gm_b16_8 gm_l22; /* p */
    GM_STACK_CHECK(&F, 2782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l25;
    uint32_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    uint8_t gm_l33;
    gm_taari1s0m51a7 gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_tij245bdr7emd gm_l41;
    uint8_t gm_l42;
    int64_t gm_l43;
    {
        void * t69 = gm_l0;
        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
        gm_l1 = t70;
        void * t71 = gm_l0;
        uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 40) + 8));
        gm_l2 = t72;
        {
            {
                uint64_t t73 = gm_l2;
                uint8_t t74 = (t73 > ((uint64_t)0ULL));
                if (!t74) {
                    goto gm_lb2;
                }
                {
                    void * t75 = gm_l0;
                    void * t76 = GM_LD(void *, (((uint8_t *)t75) + 40));
                    uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 40) + 8));
                    uint64_t t78 = gm_l2;
                    uint64_t x81 = t78;
                    uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 33, 28);
                    uint64_t t82 = r79;
                    if ((uintptr_t)t82 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t82, t77, gm_srct4c97p4hek1p, 33, 18);
                    gm_t9qkh0rsooc8d t83;
                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)59ULL));
                    gm_t3fcbuehh3bs2 t84 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t76) + (uintptr_t)t82 * 48));
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&t84) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)8ULL));
                    if (t86) {
                        gm_t9qkh0rsooc8d t87 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t84) + 8));
                        t86 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t87), ((uint8_t *)&t83));
                    }
                    uint8_t t88 = (uint8_t)(t86);
                    if (!t88) {
                        goto gm_lb2;
                    }
                }
                void * t89 = gm_l0;
                uint64_t t90 = gm_l1;
                gm_b0_1 t91 = gm_f_lex_field_index_pf905g6((void *)NULL, cx, NULL, t89, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_th2lqbo77pvsc t92;
        memset(&t92, 0, sizeof t92);
        gm_l3 = t92;
        memset(&gm_l4, 0, sizeof gm_l4);
        gm_l5 = ((uint32_t)10ULL);
        void * t93 = gm_l0;
        void * t94 = GM_LD(void *, (((uint8_t *)t93) + 8));
        uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)t93) + 8) + 8));
        uint64_t t96 = gm_l1;
        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_srct4c97p4hek1p, 42, 8);
        uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)t94) + (uintptr_t)t96 * 1));
        uint8_t t98 = ((t97 == ((uint8_t)48ULL)));
        if (t98) {
            {
                {
                    void * t99 = gm_l0;
                    gm_tqs5p4n2tq19v t100 = gm_f_peek_at_74p8lkq(t99, ((uint64_t)1ULL));
                    gm_l25 = t100;
                    uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l25))[1] != 0);
                    if (!t101) {
                        goto gm_lb4;
                    }
                    uint8_t t102 = GM_LD(uint8_t, ((uint8_t *)&gm_l25));
                    gm_l6 = t102;
                    uint8_t t103 = gm_l6;
                    gm_t4q2b5ibsrdik t104;
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)120ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 1), ((uint8_t)111ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 2), ((uint8_t)98ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 3), ((uint8_t)88ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 4), ((uint8_t)79ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 5), ((uint8_t)66ULL));
                    uint8_t t105 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 0, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 1, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 2, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 3, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 4, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 5, ((uint8_t *)&t103))) t105 = 1;
                    uint8_t t106 = (uint8_t)(t105);
                    if (t106) {
                        uint8_t t107 = gm_l6;
                        uint8_t t108 = (uint8_t)(t107 | ((uint8_t)32ULL));
                        gm_l7 = t108;
                        uint8_t t109 = gm_l6;
                        uint8_t t110 = (t109 < ((uint8_t)97ULL));
                        if (t110) {
                            {
                                {
                                    uint8_t t111 = gm_l7;
                                    uint8_t t112 = ((t111 == ((uint8_t)120ULL)));
                                    if (!t112) {
                                        goto gm_lb6;
                                    }
                                    gm_b16_8 t113;
                                    GM_ST(void *, (uint8_t *)&t113, (void *)(gm_se4629k8oa1uo));
                                    GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
                                    gm_l8 = t113;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    uint8_t t114 = gm_l7;
                                    uint8_t t115 = ((t114 == ((uint8_t)111ULL)));
                                    if (!t115) {
                                        goto gm_lb7;
                                    }
                                    gm_b16_8 t116;
                                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_se0f2jka437t4));
                                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(1));
                                    gm_l8 = t116;
                                    goto gm_lb5;
                                }
gm_lb7:;
                                {
                                    gm_b16_8 t117;
                                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s50pmptf3idds));
                                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(1));
                                    gm_l8 = t117;
                                    goto gm_lb5;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 47, 31);
                            }
gm_lb5:;
                            {
                                gm_b16_8 t118 = gm_l8;
                                gm_tnpifv20irnph t119;
                                GM_ST(gm_b16_8, ((uint8_t *)&t119 + 0), t118);
                                gm_b16_8 t120 = gm_f_format_g6sh9k2((void *)NULL, cx, NULL, t119);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                                gm_th2lqbo77pvsc t122;
                                GM_ST(uint8_t, (uint8_t *)&t122 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t122 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t122 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t122), t121);
                                ((uint8_t *)&t122)[16] = 1;
                                gm_l3 = t122;
                            }
                            {
                                gm_b16_8 t123 = gm_l8;
                                gm_tnpifv20irnph t124;
                                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t123);
                                gm_b16_8 t125 = gm_f_format_78j0ecp((void *)NULL, cx, NULL, t124);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t126);
                                ((uint8_t *)&gm_l4)[16] = 1;
                            }
                        }
                        void * t127 = gm_l0;
                        void * t128 = gm_l0;
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)2ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 55, 17);
                        uint64_t t132 = r130;
                        GM_ST(uint64_t, (((uint8_t *)t127) + 24), t132);
                        {
                            {
                                uint8_t t133 = gm_l7;
                                uint8_t t134 = ((t133 == ((uint8_t)120ULL)));
                                if (!t134) {
                                    goto gm_lb10;
                                }
                                gm_l26 = ((uint32_t)16ULL);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t135 = gm_l7;
                                uint8_t t136 = ((t135 == ((uint8_t)111ULL)));
                                if (!t136) {
                                    goto gm_lb11;
                                }
                                gm_l26 = ((uint32_t)8ULL);
                                goto gm_lb9;
                            }
gm_lb11:;
                            {
                                gm_l26 = ((uint32_t)2ULL);
                                goto gm_lb9;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 56, 25);
                        }
gm_lb9:;
                        uint32_t t137 = gm_l26;
                        gm_l5 = t137;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
    {
        void * t138 = gm_l0;
        uint32_t t139 = gm_l5;
        void * t140 = (void *)((uint8_t *)&gm_l3);
        gm_t2lqu8jsj511d t141 = gm_f_scan_digits_jhpsv6j((void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t141;
        {
            {
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t143 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint8_t t144 = ((t142 == t143));
                if (!t144) {
                    goto gm_lb14;
                }
                {
                    {
                        uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t145) {
                            goto gm_lb16;
                        }
                        gm_l27 = ((uint8_t)1);
                        goto gm_lb15;
                    }
gm_lb16:;
                    {
                        gm_l27 = ((uint8_t)0);
                        goto gm_lb15;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 66, 39);
                }
gm_lb15:;
                uint8_t t146 = gm_l27;
                if (!t146) {
                    goto gm_lb14;
                }
                {
                    uint32_t t147 = gm_l5;
                    gm_b16_8 t148 = gm_f_radix_name_5kts8t0(t147);
                    void * t149 = gm_l0;
                    void * t150 = GM_LD(void *, (((uint8_t *)t149) + 8));
                    uint64_t t151 = GM_LD(uint64_t, ((((uint8_t *)t149) + 8) + 8));
                    uint64_t t152 = gm_l1;
                    void * t153 = gm_l0;
                    uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)t153) + 24));
                    uint64_t t155 = (uintptr_t)t152;
                    uint64_t t156 = (uintptr_t)t154;
                    if (t155 > t156 || t156 > (uintptr_t)t151) gm_trap_slice(t155, t156, t151, gm_srct4c97p4hek1p, 67, 78);
                    uint64_t t157 = ((uintptr_t)t154) - (uintptr_t)t152;
                    gm_b16_8 t158;
                    GM_ST(void *, (uint8_t *)&t158, (void *)(((uint8_t *)t150 + (uintptr_t)t152 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(t157));
                    gm_t6j6smj7qoctu t159;
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t148);
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 16), t158);
                    gm_b16_8 t160 = gm_f_format_b6aggpq((void *)NULL, cx, NULL, &t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                    gm_th2lqbo77pvsc t162;
                    GM_ST(uint8_t, (uint8_t *)&t162 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&t162 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t162 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t162), t161);
                    ((uint8_t *)&t162)[16] = 1;
                    gm_l3 = t162;
                }
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
        {
            {
                uint32_t t163 = gm_l5;
                uint8_t t164 = ((t163 == ((uint32_t)10ULL)));
                if (!t164) {
                    goto gm_lb19;
                }
                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t166 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint64_t x169 = t165;
                uint64_t r167 = (uint64_t)(x169 - t166); bool o168 = r167 > x169;
                if (o168) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 69, 24);
                uint64_t t170 = r167;
                uint8_t t171 = (t170 > ((uint64_t)1ULL));
                if (!t171) {
                    goto gm_lb19;
                }
                void * t172 = gm_l0;
                void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
                uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 8) + 8));
                uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srct4c97p4hek1p, 69, 58);
                uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)t173) + (uintptr_t)t175 * 1));
                uint8_t t177 = ((t176 == ((uint8_t)48ULL)));
                if (!t177) {
                    goto gm_lb19;
                }
                {
                    {
                        uint8_t t178 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t178) {
                            goto gm_lb21;
                        }
                        gm_l28 = ((uint8_t)1);
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        gm_l28 = ((uint8_t)0);
                        goto gm_lb20;
                    }
gm_lb22:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 69, 89);
                }
gm_lb20:;
                uint8_t t179 = gm_l28;
                if (!t179) {
                    goto gm_lb19;
                }
                gm_b16_8 t180;
                GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sfd839bbgsa7s));
                GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(62));
                gm_th2lqbo77pvsc t181;
                GM_ST(uint8_t, (uint8_t *)&t181 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t181 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t181 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t181), t180);
                ((uint8_t *)&t181)[16] = 1;
                gm_l3 = t181;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
    }
    {
        memset(&gm_l10, 0, sizeof gm_l10);
        gm_t913bb735pvt5 t182;
        memset(&t182, 0, sizeof t182);
        gm_l11 = t182;
        {
            {
                uint32_t t183 = gm_l5;
                gm_tcc1rq4n1avb2 t184;
                GM_ST(uint32_t, ((uint8_t *)&t184 + 0), ((uint32_t)10ULL));
                GM_ST(uint32_t, ((uint8_t *)&t184 + 4), ((uint32_t)16ULL));
                uint8_t t185 = 0;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 0, ((uint8_t *)&t183))) t185 = 1;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 4, ((uint8_t *)&t183))) t185 = 1;
                uint8_t t186 = (uint8_t)(t185);
                if (!t186) {
                    goto gm_lb24;
                }
                void * t187 = gm_l0;
                gm_tqs5p4n2tq19v t188 = gm_f_peek_72bostn(t187);
                gm_tqs5p4n2tq19v t189;
                GM_ST(uint8_t, ((uint8_t *)&t189), ((uint8_t)46ULL));
                ((uint8_t *)&t189)[1] = 1;
                uint8_t t190 = (gm_eqb44cb3cf1n(((uint8_t *)&t188), ((uint8_t *)&t189)));
                if (!t190) {
                    goto gm_lb24;
                }
                void * t191 = gm_l0;
                uint32_t t192 = gm_l5;
                void * t193 = gm_l0;
                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)t193) + 24));
                uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                if (o196) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 76, 78);
                uint64_t t197 = r195;
                uint8_t t198 = gm_f_fraction_follows_ivbj04h(t191, t192, t197);
                if (!t198) {
                    goto gm_lb24;
                }
                void * t199 = gm_l0;
                void * t200 = gm_l0;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)t200) + 24));
                uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                if (o203) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 77, 9);
                uint64_t t204 = r202;
                GM_ST(uint64_t, (((uint8_t *)t199) + 24), t204);
                void * t205 = gm_l0;
                uint32_t t206 = gm_l5;
                void * t207 = (void *)((uint8_t *)&gm_l3);
                gm_t2lqu8jsj511d t208 = gm_f_scan_digits_jhpsv6j((void *)NULL, cx, NULL, t205, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
                GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l10), t208);
                ((uint8_t *)&gm_l10)[16] = 1;
                goto gm_lb23;
            }
gm_lb24:;
        }
gm_lb23:;
        uint32_t t209 = gm_l5;
        uint8_t t210 = ((t209 == ((uint32_t)10ULL)));
        if (t210) {
            void * t211 = gm_l0;
            gm_b16_8 t212;
            GM_ST(void *, (uint8_t *)&t212, (void *)(gm_su7ft5rc766n4));
            GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(2));
            uint8_t t213 = gm_f_at_exponent_qp4713f(t211, t212);
            if (t213) {
                void * t214 = gm_l0;
                void * t215 = (void *)((uint8_t *)&gm_l3);
                int64_t t216 = gm_f_scan_exponent_20o8k8o((void *)NULL, cx, NULL, t214, t215);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t913bb735pvt5 t217;
                GM_ST(uint8_t, (uint8_t *)&t217 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t217 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t217 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t217), t216);
                ((uint8_t *)&t217)[8] = 1;
                gm_l11 = t217;
            }
        } else {
            uint32_t t218 = gm_l5;
            uint8_t t219 = ((t218 == ((uint32_t)16ULL)));
            if (t219) {
                void * t220 = gm_l0;
                gm_b16_8 t221;
                GM_ST(void *, (uint8_t *)&t221, (void *)(gm_s15p9kmrsfogp));
                GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(1));
                uint8_t t222 = gm_f_at_exponent_qp4713f(t220, t221);
                if (t222) {
                    void * t223 = gm_l0;
                    void * t224 = (void *)((uint8_t *)&gm_l3);
                    int64_t t225 = gm_f_scan_exponent_20o8k8o((void *)NULL, cx, NULL, t223, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t913bb735pvt5 t226;
                    GM_ST(uint8_t, (uint8_t *)&t226 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t226 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t226 + 12, 0);
                    GM_ST(int64_t, ((uint8_t *)&t226), t225);
                    ((uint8_t *)&t226)[8] = 1;
                    gm_l11 = t226;
                } else {
                    {
                        {
                            {
                                {
                                    uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                                    if (t227) {
                                        goto gm_lb28;
                                    }
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb27;
                                }
gm_lb29:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 19);
                            }
gm_lb27:;
                            uint8_t t228 = gm_l29;
                            if (!t228) {
                                goto gm_lb26;
                            }
                            {
                                {
                                    uint8_t t229 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                    if (t229) {
                                        goto gm_lb31;
                                    }
                                    gm_l30 = ((uint8_t)1);
                                    goto gm_lb30;
                                }
gm_lb31:;
                                {
                                    gm_l30 = ((uint8_t)0);
                                    goto gm_lb30;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 45);
                            }
gm_lb30:;
                            uint8_t t230 = gm_l30;
                            if (!t230) {
                                goto gm_lb26;
                            }
                            gm_b16_8 t231;
                            GM_ST(void *, (uint8_t *)&t231, (void *)(gm_s5frmv5tebja4));
                            GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(49));
                            gm_th2lqbo77pvsc t232;
                            GM_ST(uint8_t, (uint8_t *)&t232 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t232 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t232 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t232), t231);
                            ((uint8_t *)&t232)[16] = 1;
                            gm_l3 = t232;
                            goto gm_lb25;
                        }
gm_lb26:;
                    }
gm_lb25:;
                }
            }
        }
    }
    {
        gm_l12 = ((uint8_t)0);
        {
            {
                uint32_t t233 = gm_l5;
                uint8_t t234 = ((t233 == ((uint32_t)10ULL)));
                if (!t234) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t235 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                        if (t235) {
                            goto gm_lb36;
                        }
                        gm_l31 = ((uint8_t)1);
                        goto gm_lb35;
                    }
gm_lb36:;
                    {
                        gm_l31 = ((uint8_t)0);
                        goto gm_lb35;
                    }
gm_lb37:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 24);
                }
gm_lb35:;
                uint8_t t236 = gm_l31;
                if (!t236) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t237 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                        if (t237) {
                            goto gm_lb39;
                        }
                        gm_l32 = ((uint8_t)1);
                        goto gm_lb38;
                    }
gm_lb39:;
                    {
                        gm_l32 = ((uint8_t)0);
                        goto gm_lb38;
                    }
gm_lb40:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 46);
                }
gm_lb38:;
                uint8_t t238 = gm_l32;
                if (!t238) {
                    goto gm_lb34;
                }
                void * t239 = gm_l0;
                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)t239) + 24));
                gm_l13 = t240;
                void * t241 = gm_l0;
                gm_b16_8 t242 = gm_f_scan_ident_h1b2n4u(t241);
                gm_taari1s0m51a7 t243 = gm_f_float_suffix_lh8qbg0(t242);
                gm_l34 = t243;
                {
                    {
                        uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                        if (t244) {
                            goto gm_lb42;
                        }
                        gm_l33 = ((uint8_t)0);
                        goto gm_lb41;
                    }
gm_lb42:;
                    {
                        gm_l33 = ((uint8_t)1);
                        goto gm_lb41;
                    }
gm_lb43:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 93, 27);
                }
gm_lb41:;
                uint8_t t245 = gm_l33;
                gm_l12 = t245;
                void * t246 = gm_l0;
                uint64_t t247 = gm_l13;
                GM_ST(uint64_t, (((uint8_t *)t246) + 24), t247);
                goto gm_lb33;
            }
gm_lb34:;
        }
gm_lb33:;
        {
            {
                uint8_t t248 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (t248) {
                    goto gm_lb45;
                }
                gm_l37 = ((uint8_t)0);
                goto gm_lb44;
            }
gm_lb45:;
            {
                gm_l37 = ((uint8_t)1);
                goto gm_lb44;
            }
gm_lb46:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 17);
        }
gm_lb44:;
        uint8_t t249 = gm_l37;
        if (t249) {
            gm_l36 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t250 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (t250) {
                        goto gm_lb48;
                    }
                    gm_l38 = ((uint8_t)0);
                    goto gm_lb47;
                }
gm_lb48:;
                {
                    gm_l38 = ((uint8_t)1);
                    goto gm_lb47;
                }
gm_lb49:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 42);
            }
gm_lb47:;
            uint8_t t251 = gm_l38;
            gm_l36 = t251;
        }
    }
    {
        uint8_t t252 = gm_l36;
        if (t252) {
            gm_l35 = ((uint8_t)1);
        } else {
            uint8_t t253 = gm_l12;
            gm_l35 = t253;
        }
        uint8_t t254 = gm_l35;
        gm_l14 = t254;
        void * t255 = gm_l0;
        gm_b16_8 t256 = gm_f_scan_ident_h1b2n4u(t255);
        gm_l15 = t256;
        gm_t46lmulm8gaj3 t257;
        memset(&t257, 0, sizeof t257);
        gm_l16 = t257;
        gm_taari1s0m51a7 t258;
        memset(&t258, 0, sizeof t258);
        gm_l17 = t258;
        uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
        uint8_t t260 = ((t259 == ((uint64_t)0ULL)));
        if (t260) {
        } else {
            uint8_t t261 = gm_l14;
            if (t261) {
                gm_b16_8 t262 = gm_l15;
                gm_taari1s0m51a7 t263 = gm_f_float_suffix_lh8qbg0(t262);
                gm_l17 = t263;
                {
                    {
                        {
                            {
                                uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l17))[1] != 0);
                                if (t264) {
                                    goto gm_lb53;
                                }
                                gm_l39 = ((uint8_t)1);
                                goto gm_lb52;
                            }
gm_lb53:;
                            {
                                gm_l39 = ((uint8_t)0);
                                goto gm_lb52;
                            }
gm_lb54:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 12);
                        }
gm_lb52:;
                        uint8_t t265 = gm_l39;
                        if (!t265) {
                            goto gm_lb51;
                        }
                        {
                            {
                                uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t266) {
                                    goto gm_lb56;
                                }
                                gm_l40 = ((uint8_t)1);
                                goto gm_lb55;
                            }
gm_lb56:;
                            {
                                gm_l40 = ((uint8_t)0);
                                goto gm_lb55;
                            }
gm_lb57:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 34);
                        }
gm_lb55:;
                        uint8_t t267 = gm_l40;
                        if (!t267) {
                            goto gm_lb51;
                        }
                        gm_b16_8 t268 = gm_l15;
                        gm_tnpifv20irnph t269;
                        GM_ST(gm_b16_8, ((uint8_t *)&t269 + 0), t268);
                        gm_b16_8 t270 = gm_f_format_convcvp((void *)NULL, cx, NULL, t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                        gm_th2lqbo77pvsc t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t272 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t272), t271);
                        ((uint8_t *)&t272)[16] = 1;
                        gm_l3 = t272;
                        goto gm_lb50;
                    }
gm_lb51:;
                }
gm_lb50:;
            } else {
                gm_b16_8 t273 = gm_l15;
                gm_f_int_suffix_j594l00((void *)&gm_l41, (void *)NULL, cx, NULL, t273);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t274 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (t274) {
                            goto gm_lb59;
                        }
                        gm_b16_8 t275 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                        gm_l18 = t275;
                        {
                            {
                                uint8_t t276 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t276) {
                                    goto gm_lb61;
                                }
                                gm_l42 = ((uint8_t)1);
                                goto gm_lb60;
                            }
gm_lb61:;
                            {
                                gm_l42 = ((uint8_t)0);
                                goto gm_lb60;
                            }
gm_lb62:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 112, 20);
                        }
gm_lb60:;
                        uint8_t t277 = gm_l42;
                        if (t277) {
                            gm_b16_8 t278 = gm_l18;
                            gm_th2lqbo77pvsc t279;
                            GM_ST(uint8_t, (uint8_t *)&t279 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t279 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t279 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279), t278);
                            ((uint8_t *)&t279)[16] = 1;
                            gm_l3 = t279;
                        }
                        goto gm_lb58;
                    }
gm_lb59:;
                    {
                        uint8_t t280 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (!t280) {
                            goto gm_lb63;
                        }
                        gm_tj2m9dbh1ekv6 t281 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&gm_l41) + 8));
                        gm_l19 = t281;
                        gm_tj2m9dbh1ekv6 t282 = gm_l19;
                        gm_t46lmulm8gaj3 t283;
                        GM_ST(uint8_t, (uint8_t *)&t283 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t283 + 10, 0);
                        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t283), t282);
                        ((uint8_t *)&t283)[8] = 1;
                        gm_l16 = t283;
                        goto gm_lb58;
                    }
gm_lb63:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 110, 9);
                }
gm_lb58:;
            }
        }
    }
    {
        {
            {
                uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                if (!t284) {
                    goto gm_lb65;
                }
                gm_b16_8 t285 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_l20 = t285;
                {
                    void * t286 = gm_l0;
                    uint64_t t287 = gm_l1;
                    void * t288 = gm_l0;
                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)t288) + 24));
                    gm_tl874t2atnlh3 t290 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t286, t287, t289));
                    gm_b16_8 t291 = gm_l20;
                    gm_t4gut2c9fj1kt t292;
                    gm_f_error_s6hn871((void *)&t292, (void *)NULL, cx, NULL, t290, t291);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t292;
                }
                {
                    {
                        uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
                        if (!t293) {
                            goto gm_lb67;
                        }
                        gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_l22 = t294;
                        void * t295 = (void *)((uint8_t *)&F.l21);
                        gm_b16_8 t296 = gm_l22;
                        gm_tnpifv20irnph t297;
                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t296);
                        gm_b16_8 t298 = gm_f_format_ooibcq2((void *)NULL, cx, NULL, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                        void * t300 = gm_l0;
                        uint64_t t301 = gm_l1;
                        uint64_t t302 = gm_l1;
                        uint64_t r303; bool o304 = __builtin_add_overflow(t302, ((uint64_t)2ULL), &r303);
                        if (o304) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 120, 81);
                        uint64_t t305 = r303;
                        gm_tl874t2atnlh3 t306 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t300, t301, t305));
                        gm_b16_8 t307 = gm_l22;
                        gm_b0_1 t308 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t295, t299, t306, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb66;
                    }
gm_lb67:;
                }
gm_lb66:;
                {
                    void * t309 = gm_l0;
                    void * t310 = GM_LD(void *, (((uint8_t *)t309) + 32));
                    gm_b0_1 t311 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t310, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l21)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb64;
            }
gm_lb65:;
        }
gm_lb64:;
        uint8_t t312 = gm_l14;
        if (t312) {
            {
                void * t313 = gm_l0;
                uint32_t t314 = gm_l5;
                gm_t2lqu8jsj511d t315 = gm_l9;
                uint8_t t316 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                gm_tc70a9dbbmgkg t317 = GM_LD(gm_tc70a9dbbmgkg, ((uint8_t *)&gm_l10));
                if (t316) {
                    int64_t t318 = GM_LD(int64_t, ((uint8_t *)&gm_l11));
                    gm_l43 = t318;
                } else {
                    gm_l43 = ((int64_t)0LL);
                }
                int64_t t319 = gm_l43;
                gm_f_float_value_ip18r0p((void *)&F.l23, (void *)NULL, cx, NULL, t313, t314, t315, &t317, t319);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t320 = gm_l0;
                gm_taari1s0m51a7 t321 = gm_l17;
                gm_t5sshbe29di0m t322 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l23));
                gm_ttiv0pq08sptj t323;
                GM_ST(uint16_t, (uint8_t *)&t323 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&t323 + 100, 0);
                GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t323 + 0), t322);
                GM_ST(gm_taari1s0m51a7, ((uint8_t *)&t323 + 96), t321);
                void * t324 = gm_f_new_j2spmhj((void *)NULL, cx, NULL, &t323, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klutsknlgnh)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t325 = gm_l1;
                void * t326 = gm_l0;
                uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)t326) + 24));
                gm_t3fcbuehh3bs2 t328;
                GM_ST(uint8_t, (uint8_t *)&t328 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t328 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t328 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t328 + 8), t324);
                gm_b0_1 t329 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t320, &t328, t325, t327);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        } else {
            {
                void * t330 = gm_l0;
                gm_t2lqu8jsj511d t331 = gm_l9;
                uint32_t t332 = gm_l5;
                gm_f_int_value_cnmrbr4((void *)&F.l24, (void *)NULL, cx, NULL, t330, t331, t332);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t333 = gm_l0;
                gm_t46lmulm8gaj3 t334 = gm_l16;
                gm_tbil905j7kv47 t335 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l24));
                gm_t4deu3b7rqgg6 t336;
                GM_ST(uint8_t, (uint8_t *)&t336 + 61, 0);
                GM_ST(uint16_t, (uint8_t *)&t336 + 62, 0);
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t336 + 0), t335);
                GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t336 + 48), t334);
                GM_ST(uint8_t, ((uint8_t *)&t336 + 60), ((uint8_t)0));
                void * t337 = gm_f_new_q1fs5ps((void *)NULL, cx, NULL, &t336, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k65opt6g4vq)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t338 = gm_l1;
                void * t339 = gm_l0;
                uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)t339) + 24));
                gm_t3fcbuehh3bs2 t341;
                GM_ST(uint8_t, (uint8_t *)&t341 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t341 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t341 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t341 + 0), ((uint8_t)3ULL));
                GM_ST(void *, ((uint8_t *)&t341 + 8), t337);
                gm_b0_1 t342 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t333, &t341, t338, t340);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_number_9j9sdfi F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* n */
    gm_th2lqbo77pvsc gm_l3; /* err */
    gm_th2lqbo77pvsc gm_l4; /* prefix_fix */
    uint32_t gm_l5; /* radix */
    uint8_t gm_l6; /* c */
    uint8_t gm_l7; /* lower */
    gm_b16_8 gm_l8; /* letter */
    gm_t2lqu8jsj511d gm_l9; /* int_part */
    gm_tc70a9dbbmgkg gm_l10; /* frac_part */
    gm_t913bb735pvt5 gm_l11; /* exp */
    uint8_t gm_l12; /* float_by_suffix */
    uint64_t gm_l13; /* at */
    uint8_t gm_l14; /* is_float */
    gm_b16_8 gm_l15; /* suffix */
    gm_t46lmulm8gaj3 gm_l16; /* int_sfx */
    gm_taari1s0m51a7 gm_l17; /* float_sfx */
    gm_b16_8 gm_l18; /* message */
    gm_tj2m9dbh1ekv6 gm_l19; /* s */
    gm_b16_8 gm_l20; /* message */
    gm_b16_8 gm_l22; /* p */
    GM_STACK_CHECK(&F, 2782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l25;
    uint32_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    uint8_t gm_l33;
    gm_taari1s0m51a7 gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_tij245bdr7emd gm_l41;
    uint8_t gm_l42;
    int64_t gm_l43;
    {
        void * t69 = gm_l0;
        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
        gm_l1 = t70;
        void * t71 = gm_l0;
        uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 40) + 8));
        gm_l2 = t72;
        {
            {
                uint64_t t73 = gm_l2;
                uint8_t t74 = (t73 > ((uint64_t)0ULL));
                if (!t74) {
                    goto gm_lb2;
                }
                {
                    void * t75 = gm_l0;
                    void * t76 = GM_LD(void *, (((uint8_t *)t75) + 40));
                    uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 40) + 8));
                    uint64_t t78 = gm_l2;
                    uint64_t x81 = t78;
                    uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 33, 28);
                    uint64_t t82 = r79;
                    if ((uintptr_t)t82 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t82, t77, gm_srct4c97p4hek1p, 33, 18);
                    gm_t9qkh0rsooc8d t83;
                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)59ULL));
                    gm_t3fcbuehh3bs2 t84 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t76) + (uintptr_t)t82 * 48));
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&t84) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)8ULL));
                    if (t86) {
                        gm_t9qkh0rsooc8d t87 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t84) + 8));
                        t86 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t87), ((uint8_t *)&t83));
                    }
                    uint8_t t88 = (uint8_t)(t86);
                    if (!t88) {
                        goto gm_lb2;
                    }
                }
                void * t89 = gm_l0;
                uint64_t t90 = gm_l1;
                gm_b0_1 t91 = gm_f_lex_field_index_pf905g6_s3ehn79((void *)NULL, cx, NULL, t89, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_th2lqbo77pvsc t92;
        memset(&t92, 0, sizeof t92);
        gm_l3 = t92;
        memset(&gm_l4, 0, sizeof gm_l4);
        gm_l5 = ((uint32_t)10ULL);
        void * t93 = gm_l0;
        void * t94 = GM_LD(void *, (((uint8_t *)t93) + 8));
        uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)t93) + 8) + 8));
        uint64_t t96 = gm_l1;
        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_srct4c97p4hek1p, 42, 8);
        uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)t94) + (uintptr_t)t96 * 1));
        uint8_t t98 = ((t97 == ((uint8_t)48ULL)));
        if (t98) {
            {
                {
                    void * t99 = gm_l0;
                    gm_tqs5p4n2tq19v t100 = gm_f_peek_at_74p8lkq(t99, ((uint64_t)1ULL));
                    gm_l25 = t100;
                    uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l25))[1] != 0);
                    if (!t101) {
                        goto gm_lb4;
                    }
                    uint8_t t102 = GM_LD(uint8_t, ((uint8_t *)&gm_l25));
                    gm_l6 = t102;
                    uint8_t t103 = gm_l6;
                    gm_t4q2b5ibsrdik t104;
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)120ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 1), ((uint8_t)111ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 2), ((uint8_t)98ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 3), ((uint8_t)88ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 4), ((uint8_t)79ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 5), ((uint8_t)66ULL));
                    uint8_t t105 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 0, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 1, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 2, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 3, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 4, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 5, ((uint8_t *)&t103))) t105 = 1;
                    uint8_t t106 = (uint8_t)(t105);
                    if (t106) {
                        uint8_t t107 = gm_l6;
                        uint8_t t108 = (uint8_t)(t107 | ((uint8_t)32ULL));
                        gm_l7 = t108;
                        uint8_t t109 = gm_l6;
                        uint8_t t110 = (t109 < ((uint8_t)97ULL));
                        if (t110) {
                            {
                                {
                                    uint8_t t111 = gm_l7;
                                    uint8_t t112 = ((t111 == ((uint8_t)120ULL)));
                                    if (!t112) {
                                        goto gm_lb6;
                                    }
                                    gm_b16_8 t113;
                                    GM_ST(void *, (uint8_t *)&t113, (void *)(gm_se4629k8oa1uo));
                                    GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
                                    gm_l8 = t113;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    uint8_t t114 = gm_l7;
                                    uint8_t t115 = ((t114 == ((uint8_t)111ULL)));
                                    if (!t115) {
                                        goto gm_lb7;
                                    }
                                    gm_b16_8 t116;
                                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_se0f2jka437t4));
                                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(1));
                                    gm_l8 = t116;
                                    goto gm_lb5;
                                }
gm_lb7:;
                                {
                                    gm_b16_8 t117;
                                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s50pmptf3idds));
                                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(1));
                                    gm_l8 = t117;
                                    goto gm_lb5;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 47, 31);
                            }
gm_lb5:;
                            {
                                gm_b16_8 t118 = gm_l8;
                                gm_tnpifv20irnph t119;
                                GM_ST(gm_b16_8, ((uint8_t *)&t119 + 0), t118);
                                gm_b16_8 t120 = gm_f_format_g6sh9k2_s3ehn79((void *)NULL, cx, NULL, t119);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                                gm_th2lqbo77pvsc t122;
                                GM_ST(uint8_t, (uint8_t *)&t122 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t122 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t122 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t122), t121);
                                ((uint8_t *)&t122)[16] = 1;
                                gm_l3 = t122;
                            }
                            {
                                gm_b16_8 t123 = gm_l8;
                                gm_tnpifv20irnph t124;
                                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t123);
                                gm_b16_8 t125 = gm_f_format_78j0ecp_s3ehn79((void *)NULL, cx, NULL, t124);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t126);
                                ((uint8_t *)&gm_l4)[16] = 1;
                            }
                        }
                        void * t127 = gm_l0;
                        void * t128 = gm_l0;
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)2ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 55, 17);
                        uint64_t t132 = r130;
                        GM_ST(uint64_t, (((uint8_t *)t127) + 24), t132);
                        {
                            {
                                uint8_t t133 = gm_l7;
                                uint8_t t134 = ((t133 == ((uint8_t)120ULL)));
                                if (!t134) {
                                    goto gm_lb10;
                                }
                                gm_l26 = ((uint32_t)16ULL);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t135 = gm_l7;
                                uint8_t t136 = ((t135 == ((uint8_t)111ULL)));
                                if (!t136) {
                                    goto gm_lb11;
                                }
                                gm_l26 = ((uint32_t)8ULL);
                                goto gm_lb9;
                            }
gm_lb11:;
                            {
                                gm_l26 = ((uint32_t)2ULL);
                                goto gm_lb9;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 56, 25);
                        }
gm_lb9:;
                        uint32_t t137 = gm_l26;
                        gm_l5 = t137;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
    {
        void * t138 = gm_l0;
        uint32_t t139 = gm_l5;
        void * t140 = (void *)((uint8_t *)&gm_l3);
        gm_t2lqu8jsj511d t141 = gm_f_scan_digits_jhpsv6j_s3ehn79((void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t141;
        {
            {
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t143 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint8_t t144 = ((t142 == t143));
                if (!t144) {
                    goto gm_lb14;
                }
                {
                    {
                        uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t145) {
                            goto gm_lb16;
                        }
                        gm_l27 = ((uint8_t)1);
                        goto gm_lb15;
                    }
gm_lb16:;
                    {
                        gm_l27 = ((uint8_t)0);
                        goto gm_lb15;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 66, 39);
                }
gm_lb15:;
                uint8_t t146 = gm_l27;
                if (!t146) {
                    goto gm_lb14;
                }
                {
                    uint32_t t147 = gm_l5;
                    gm_b16_8 t148 = gm_f_radix_name_5kts8t0(t147);
                    void * t149 = gm_l0;
                    void * t150 = GM_LD(void *, (((uint8_t *)t149) + 8));
                    uint64_t t151 = GM_LD(uint64_t, ((((uint8_t *)t149) + 8) + 8));
                    uint64_t t152 = gm_l1;
                    void * t153 = gm_l0;
                    uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)t153) + 24));
                    uint64_t t155 = (uintptr_t)t152;
                    uint64_t t156 = (uintptr_t)t154;
                    if (t155 > t156 || t156 > (uintptr_t)t151) gm_trap_slice(t155, t156, t151, gm_srct4c97p4hek1p, 67, 78);
                    uint64_t t157 = ((uintptr_t)t154) - (uintptr_t)t152;
                    gm_b16_8 t158;
                    GM_ST(void *, (uint8_t *)&t158, (void *)(((uint8_t *)t150 + (uintptr_t)t152 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(t157));
                    gm_t6j6smj7qoctu t159;
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t148);
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 16), t158);
                    gm_b16_8 t160 = gm_f_format_b6aggpq_s3ehn79((void *)NULL, cx, NULL, &t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                    gm_th2lqbo77pvsc t162;
                    GM_ST(uint8_t, (uint8_t *)&t162 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&t162 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t162 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t162), t161);
                    ((uint8_t *)&t162)[16] = 1;
                    gm_l3 = t162;
                }
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
        {
            {
                uint32_t t163 = gm_l5;
                uint8_t t164 = ((t163 == ((uint32_t)10ULL)));
                if (!t164) {
                    goto gm_lb19;
                }
                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t166 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint64_t x169 = t165;
                uint64_t r167 = (uint64_t)(x169 - t166); bool o168 = r167 > x169;
                if (o168) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 69, 24);
                uint64_t t170 = r167;
                uint8_t t171 = (t170 > ((uint64_t)1ULL));
                if (!t171) {
                    goto gm_lb19;
                }
                void * t172 = gm_l0;
                void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
                uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 8) + 8));
                uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srct4c97p4hek1p, 69, 58);
                uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)t173) + (uintptr_t)t175 * 1));
                uint8_t t177 = ((t176 == ((uint8_t)48ULL)));
                if (!t177) {
                    goto gm_lb19;
                }
                {
                    {
                        uint8_t t178 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t178) {
                            goto gm_lb21;
                        }
                        gm_l28 = ((uint8_t)1);
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        gm_l28 = ((uint8_t)0);
                        goto gm_lb20;
                    }
gm_lb22:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 69, 89);
                }
gm_lb20:;
                uint8_t t179 = gm_l28;
                if (!t179) {
                    goto gm_lb19;
                }
                gm_b16_8 t180;
                GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sfd839bbgsa7s));
                GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(62));
                gm_th2lqbo77pvsc t181;
                GM_ST(uint8_t, (uint8_t *)&t181 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t181 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t181 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t181), t180);
                ((uint8_t *)&t181)[16] = 1;
                gm_l3 = t181;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
    }
    {
        memset(&gm_l10, 0, sizeof gm_l10);
        gm_t913bb735pvt5 t182;
        memset(&t182, 0, sizeof t182);
        gm_l11 = t182;
        {
            {
                uint32_t t183 = gm_l5;
                gm_tcc1rq4n1avb2 t184;
                GM_ST(uint32_t, ((uint8_t *)&t184 + 0), ((uint32_t)10ULL));
                GM_ST(uint32_t, ((uint8_t *)&t184 + 4), ((uint32_t)16ULL));
                uint8_t t185 = 0;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 0, ((uint8_t *)&t183))) t185 = 1;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 4, ((uint8_t *)&t183))) t185 = 1;
                uint8_t t186 = (uint8_t)(t185);
                if (!t186) {
                    goto gm_lb24;
                }
                void * t187 = gm_l0;
                gm_tqs5p4n2tq19v t188 = gm_f_peek_72bostn(t187);
                gm_tqs5p4n2tq19v t189;
                GM_ST(uint8_t, ((uint8_t *)&t189), ((uint8_t)46ULL));
                ((uint8_t *)&t189)[1] = 1;
                uint8_t t190 = (gm_eqb44cb3cf1n(((uint8_t *)&t188), ((uint8_t *)&t189)));
                if (!t190) {
                    goto gm_lb24;
                }
                void * t191 = gm_l0;
                uint32_t t192 = gm_l5;
                void * t193 = gm_l0;
                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)t193) + 24));
                uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                if (o196) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 76, 78);
                uint64_t t197 = r195;
                uint8_t t198 = gm_f_fraction_follows_ivbj04h(t191, t192, t197);
                if (!t198) {
                    goto gm_lb24;
                }
                void * t199 = gm_l0;
                void * t200 = gm_l0;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)t200) + 24));
                uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                if (o203) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 77, 9);
                uint64_t t204 = r202;
                GM_ST(uint64_t, (((uint8_t *)t199) + 24), t204);
                void * t205 = gm_l0;
                uint32_t t206 = gm_l5;
                void * t207 = (void *)((uint8_t *)&gm_l3);
                gm_t2lqu8jsj511d t208 = gm_f_scan_digits_jhpsv6j_s3ehn79((void *)NULL, cx, NULL, t205, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
                GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l10), t208);
                ((uint8_t *)&gm_l10)[16] = 1;
                goto gm_lb23;
            }
gm_lb24:;
        }
gm_lb23:;
        uint32_t t209 = gm_l5;
        uint8_t t210 = ((t209 == ((uint32_t)10ULL)));
        if (t210) {
            void * t211 = gm_l0;
            gm_b16_8 t212;
            GM_ST(void *, (uint8_t *)&t212, (void *)(gm_su7ft5rc766n4));
            GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(2));
            uint8_t t213 = gm_f_at_exponent_qp4713f(t211, t212);
            if (t213) {
                void * t214 = gm_l0;
                void * t215 = (void *)((uint8_t *)&gm_l3);
                int64_t t216 = gm_f_scan_exponent_20o8k8o_s3ehn79((void *)NULL, cx, NULL, t214, t215);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t913bb735pvt5 t217;
                GM_ST(uint8_t, (uint8_t *)&t217 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t217 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t217 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t217), t216);
                ((uint8_t *)&t217)[8] = 1;
                gm_l11 = t217;
            }
        } else {
            uint32_t t218 = gm_l5;
            uint8_t t219 = ((t218 == ((uint32_t)16ULL)));
            if (t219) {
                void * t220 = gm_l0;
                gm_b16_8 t221;
                GM_ST(void *, (uint8_t *)&t221, (void *)(gm_s15p9kmrsfogp));
                GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(1));
                uint8_t t222 = gm_f_at_exponent_qp4713f(t220, t221);
                if (t222) {
                    void * t223 = gm_l0;
                    void * t224 = (void *)((uint8_t *)&gm_l3);
                    int64_t t225 = gm_f_scan_exponent_20o8k8o_s3ehn79((void *)NULL, cx, NULL, t223, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t913bb735pvt5 t226;
                    GM_ST(uint8_t, (uint8_t *)&t226 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t226 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t226 + 12, 0);
                    GM_ST(int64_t, ((uint8_t *)&t226), t225);
                    ((uint8_t *)&t226)[8] = 1;
                    gm_l11 = t226;
                } else {
                    {
                        {
                            {
                                {
                                    uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                                    if (t227) {
                                        goto gm_lb28;
                                    }
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb27;
                                }
gm_lb29:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 19);
                            }
gm_lb27:;
                            uint8_t t228 = gm_l29;
                            if (!t228) {
                                goto gm_lb26;
                            }
                            {
                                {
                                    uint8_t t229 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                    if (t229) {
                                        goto gm_lb31;
                                    }
                                    gm_l30 = ((uint8_t)1);
                                    goto gm_lb30;
                                }
gm_lb31:;
                                {
                                    gm_l30 = ((uint8_t)0);
                                    goto gm_lb30;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 45);
                            }
gm_lb30:;
                            uint8_t t230 = gm_l30;
                            if (!t230) {
                                goto gm_lb26;
                            }
                            gm_b16_8 t231;
                            GM_ST(void *, (uint8_t *)&t231, (void *)(gm_s5frmv5tebja4));
                            GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(49));
                            gm_th2lqbo77pvsc t232;
                            GM_ST(uint8_t, (uint8_t *)&t232 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t232 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t232 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t232), t231);
                            ((uint8_t *)&t232)[16] = 1;
                            gm_l3 = t232;
                            goto gm_lb25;
                        }
gm_lb26:;
                    }
gm_lb25:;
                }
            }
        }
    }
    {
        gm_l12 = ((uint8_t)0);
        {
            {
                uint32_t t233 = gm_l5;
                uint8_t t234 = ((t233 == ((uint32_t)10ULL)));
                if (!t234) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t235 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                        if (t235) {
                            goto gm_lb36;
                        }
                        gm_l31 = ((uint8_t)1);
                        goto gm_lb35;
                    }
gm_lb36:;
                    {
                        gm_l31 = ((uint8_t)0);
                        goto gm_lb35;
                    }
gm_lb37:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 24);
                }
gm_lb35:;
                uint8_t t236 = gm_l31;
                if (!t236) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t237 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                        if (t237) {
                            goto gm_lb39;
                        }
                        gm_l32 = ((uint8_t)1);
                        goto gm_lb38;
                    }
gm_lb39:;
                    {
                        gm_l32 = ((uint8_t)0);
                        goto gm_lb38;
                    }
gm_lb40:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 46);
                }
gm_lb38:;
                uint8_t t238 = gm_l32;
                if (!t238) {
                    goto gm_lb34;
                }
                void * t239 = gm_l0;
                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)t239) + 24));
                gm_l13 = t240;
                void * t241 = gm_l0;
                gm_b16_8 t242 = gm_f_scan_ident_h1b2n4u(t241);
                gm_taari1s0m51a7 t243 = gm_f_float_suffix_lh8qbg0(t242);
                gm_l34 = t243;
                {
                    {
                        uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                        if (t244) {
                            goto gm_lb42;
                        }
                        gm_l33 = ((uint8_t)0);
                        goto gm_lb41;
                    }
gm_lb42:;
                    {
                        gm_l33 = ((uint8_t)1);
                        goto gm_lb41;
                    }
gm_lb43:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 93, 27);
                }
gm_lb41:;
                uint8_t t245 = gm_l33;
                gm_l12 = t245;
                void * t246 = gm_l0;
                uint64_t t247 = gm_l13;
                GM_ST(uint64_t, (((uint8_t *)t246) + 24), t247);
                goto gm_lb33;
            }
gm_lb34:;
        }
gm_lb33:;
        {
            {
                uint8_t t248 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (t248) {
                    goto gm_lb45;
                }
                gm_l37 = ((uint8_t)0);
                goto gm_lb44;
            }
gm_lb45:;
            {
                gm_l37 = ((uint8_t)1);
                goto gm_lb44;
            }
gm_lb46:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 17);
        }
gm_lb44:;
        uint8_t t249 = gm_l37;
        if (t249) {
            gm_l36 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t250 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (t250) {
                        goto gm_lb48;
                    }
                    gm_l38 = ((uint8_t)0);
                    goto gm_lb47;
                }
gm_lb48:;
                {
                    gm_l38 = ((uint8_t)1);
                    goto gm_lb47;
                }
gm_lb49:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 42);
            }
gm_lb47:;
            uint8_t t251 = gm_l38;
            gm_l36 = t251;
        }
    }
    {
        uint8_t t252 = gm_l36;
        if (t252) {
            gm_l35 = ((uint8_t)1);
        } else {
            uint8_t t253 = gm_l12;
            gm_l35 = t253;
        }
        uint8_t t254 = gm_l35;
        gm_l14 = t254;
        void * t255 = gm_l0;
        gm_b16_8 t256 = gm_f_scan_ident_h1b2n4u(t255);
        gm_l15 = t256;
        gm_t46lmulm8gaj3 t257;
        memset(&t257, 0, sizeof t257);
        gm_l16 = t257;
        gm_taari1s0m51a7 t258;
        memset(&t258, 0, sizeof t258);
        gm_l17 = t258;
        uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
        uint8_t t260 = ((t259 == ((uint64_t)0ULL)));
        if (t260) {
        } else {
            uint8_t t261 = gm_l14;
            if (t261) {
                gm_b16_8 t262 = gm_l15;
                gm_taari1s0m51a7 t263 = gm_f_float_suffix_lh8qbg0(t262);
                gm_l17 = t263;
                {
                    {
                        {
                            {
                                uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l17))[1] != 0);
                                if (t264) {
                                    goto gm_lb53;
                                }
                                gm_l39 = ((uint8_t)1);
                                goto gm_lb52;
                            }
gm_lb53:;
                            {
                                gm_l39 = ((uint8_t)0);
                                goto gm_lb52;
                            }
gm_lb54:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 12);
                        }
gm_lb52:;
                        uint8_t t265 = gm_l39;
                        if (!t265) {
                            goto gm_lb51;
                        }
                        {
                            {
                                uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t266) {
                                    goto gm_lb56;
                                }
                                gm_l40 = ((uint8_t)1);
                                goto gm_lb55;
                            }
gm_lb56:;
                            {
                                gm_l40 = ((uint8_t)0);
                                goto gm_lb55;
                            }
gm_lb57:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 34);
                        }
gm_lb55:;
                        uint8_t t267 = gm_l40;
                        if (!t267) {
                            goto gm_lb51;
                        }
                        gm_b16_8 t268 = gm_l15;
                        gm_tnpifv20irnph t269;
                        GM_ST(gm_b16_8, ((uint8_t *)&t269 + 0), t268);
                        gm_b16_8 t270 = gm_f_format_convcvp_s3ehn79((void *)NULL, cx, NULL, t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                        gm_th2lqbo77pvsc t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t272 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t272), t271);
                        ((uint8_t *)&t272)[16] = 1;
                        gm_l3 = t272;
                        goto gm_lb50;
                    }
gm_lb51:;
                }
gm_lb50:;
            } else {
                gm_b16_8 t273 = gm_l15;
                gm_f_int_suffix_j594l00_s3ehn79((void *)&gm_l41, (void *)NULL, cx, NULL, t273);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t274 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (t274) {
                            goto gm_lb59;
                        }
                        gm_b16_8 t275 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                        gm_l18 = t275;
                        {
                            {
                                uint8_t t276 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t276) {
                                    goto gm_lb61;
                                }
                                gm_l42 = ((uint8_t)1);
                                goto gm_lb60;
                            }
gm_lb61:;
                            {
                                gm_l42 = ((uint8_t)0);
                                goto gm_lb60;
                            }
gm_lb62:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 112, 20);
                        }
gm_lb60:;
                        uint8_t t277 = gm_l42;
                        if (t277) {
                            gm_b16_8 t278 = gm_l18;
                            gm_th2lqbo77pvsc t279;
                            GM_ST(uint8_t, (uint8_t *)&t279 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t279 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t279 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279), t278);
                            ((uint8_t *)&t279)[16] = 1;
                            gm_l3 = t279;
                        }
                        goto gm_lb58;
                    }
gm_lb59:;
                    {
                        uint8_t t280 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (!t280) {
                            goto gm_lb63;
                        }
                        gm_tj2m9dbh1ekv6 t281 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&gm_l41) + 8));
                        gm_l19 = t281;
                        gm_tj2m9dbh1ekv6 t282 = gm_l19;
                        gm_t46lmulm8gaj3 t283;
                        GM_ST(uint8_t, (uint8_t *)&t283 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t283 + 10, 0);
                        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t283), t282);
                        ((uint8_t *)&t283)[8] = 1;
                        gm_l16 = t283;
                        goto gm_lb58;
                    }
gm_lb63:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 110, 9);
                }
gm_lb58:;
            }
        }
    }
    {
        {
            {
                uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                if (!t284) {
                    goto gm_lb65;
                }
                gm_b16_8 t285 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_l20 = t285;
                {
                    void * t286 = gm_l0;
                    uint64_t t287 = gm_l1;
                    void * t288 = gm_l0;
                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)t288) + 24));
                    gm_tl874t2atnlh3 t290 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t286, t287, t289));
                    gm_b16_8 t291 = gm_l20;
                    gm_t4gut2c9fj1kt t292;
                    gm_f_error_s6hn871_s3ehn79((void *)&t292, (void *)NULL, cx, NULL, t290, t291);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t292;
                }
                {
                    {
                        uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
                        if (!t293) {
                            goto gm_lb67;
                        }
                        gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_l22 = t294;
                        void * t295 = (void *)((uint8_t *)&F.l21);
                        gm_b16_8 t296 = gm_l22;
                        gm_tnpifv20irnph t297;
                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t296);
                        gm_b16_8 t298 = gm_f_format_ooibcq2_s3ehn79((void *)NULL, cx, NULL, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                        void * t300 = gm_l0;
                        uint64_t t301 = gm_l1;
                        uint64_t t302 = gm_l1;
                        uint64_t r303; bool o304 = __builtin_add_overflow(t302, ((uint64_t)2ULL), &r303);
                        if (o304) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 120, 81);
                        uint64_t t305 = r303;
                        gm_tl874t2atnlh3 t306 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t300, t301, t305));
                        gm_b16_8 t307 = gm_l22;
                        gm_b0_1 t308 = gm_f_add_fix_0gkcr4c_s3ehn79((void *)NULL, cx, NULL, t295, t299, t306, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb66;
                    }
gm_lb67:;
                }
gm_lb66:;
                {
                    void * t309 = gm_l0;
                    void * t310 = GM_LD(void *, (((uint8_t *)t309) + 32));
                    gm_b0_1 t311 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t310, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l21)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb64;
            }
gm_lb65:;
        }
gm_lb64:;
        uint8_t t312 = gm_l14;
        if (t312) {
            {
                void * t313 = gm_l0;
                uint32_t t314 = gm_l5;
                gm_t2lqu8jsj511d t315 = gm_l9;
                uint8_t t316 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                gm_tc70a9dbbmgkg t317 = GM_LD(gm_tc70a9dbbmgkg, ((uint8_t *)&gm_l10));
                if (t316) {
                    int64_t t318 = GM_LD(int64_t, ((uint8_t *)&gm_l11));
                    gm_l43 = t318;
                } else {
                    gm_l43 = ((int64_t)0LL);
                }
                int64_t t319 = gm_l43;
                gm_f_float_value_ip18r0p_s3ehn79((void *)&F.l23, (void *)NULL, cx, NULL, t313, t314, t315, &t317, t319);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t320 = gm_l0;
                gm_taari1s0m51a7 t321 = gm_l17;
                gm_t5sshbe29di0m t322 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l23));
                gm_ttiv0pq08sptj t323;
                GM_ST(uint16_t, (uint8_t *)&t323 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&t323 + 100, 0);
                GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t323 + 0), t322);
                GM_ST(gm_taari1s0m51a7, ((uint8_t *)&t323 + 96), t321);
                void * t324 = gm_f_new_j2spmhj_s3ehn79((void *)NULL, cx, NULL, &t323, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klutsknlgnh)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t325 = gm_l1;
                void * t326 = gm_l0;
                uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)t326) + 24));
                gm_t3fcbuehh3bs2 t328;
                GM_ST(uint8_t, (uint8_t *)&t328 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t328 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t328 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t328 + 8), t324);
                gm_b0_1 t329 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t320, &t328, t325, t327);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        } else {
            {
                void * t330 = gm_l0;
                gm_t2lqu8jsj511d t331 = gm_l9;
                uint32_t t332 = gm_l5;
                gm_f_int_value_cnmrbr4_s3ehn79((void *)&F.l24, (void *)NULL, cx, NULL, t330, t331, t332);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t333 = gm_l0;
                gm_t46lmulm8gaj3 t334 = gm_l16;
                gm_tbil905j7kv47 t335 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l24));
                gm_t4deu3b7rqgg6 t336;
                GM_ST(uint8_t, (uint8_t *)&t336 + 61, 0);
                GM_ST(uint16_t, (uint8_t *)&t336 + 62, 0);
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t336 + 0), t335);
                GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t336 + 48), t334);
                GM_ST(uint8_t, ((uint8_t *)&t336 + 60), ((uint8_t)0));
                void * t337 = gm_f_new_q1fs5ps_s3ehn79((void *)NULL, cx, NULL, &t336, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k65opt6g4vq)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t338 = gm_l1;
                void * t339 = gm_l0;
                uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)t339) + 24));
                gm_t3fcbuehh3bs2 t341;
                GM_ST(uint8_t, (uint8_t *)&t341 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t341 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t341 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t341 + 0), ((uint8_t)3ULL));
                GM_ST(void *, ((uint8_t *)&t341 + 8), t337);
                gm_b0_1 t342 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t333, &t341, t338, t340);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_number_9j9sdfi F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* n */
    gm_th2lqbo77pvsc gm_l3; /* err */
    gm_th2lqbo77pvsc gm_l4; /* prefix_fix */
    uint32_t gm_l5; /* radix */
    uint8_t gm_l6; /* c */
    uint8_t gm_l7; /* lower */
    gm_b16_8 gm_l8; /* letter */
    gm_t2lqu8jsj511d gm_l9; /* int_part */
    gm_tc70a9dbbmgkg gm_l10; /* frac_part */
    gm_t913bb735pvt5 gm_l11; /* exp */
    uint8_t gm_l12; /* float_by_suffix */
    uint64_t gm_l13; /* at */
    uint8_t gm_l14; /* is_float */
    gm_b16_8 gm_l15; /* suffix */
    gm_t46lmulm8gaj3 gm_l16; /* int_sfx */
    gm_taari1s0m51a7 gm_l17; /* float_sfx */
    gm_b16_8 gm_l18; /* message */
    gm_tj2m9dbh1ekv6 gm_l19; /* s */
    gm_b16_8 gm_l20; /* message */
    gm_b16_8 gm_l22; /* p */
    GM_STACK_CHECK(&F, 2782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l25;
    uint32_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    uint8_t gm_l33;
    gm_taari1s0m51a7 gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_tij245bdr7emd gm_l41;
    uint8_t gm_l42;
    int64_t gm_l43;
    {
        void * t69 = gm_l0;
        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
        gm_l1 = t70;
        void * t71 = gm_l0;
        uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 40) + 8));
        gm_l2 = t72;
        {
            {
                uint64_t t73 = gm_l2;
                uint8_t t74 = (t73 > ((uint64_t)0ULL));
                if (!t74) {
                    goto gm_lb2;
                }
                {
                    void * t75 = gm_l0;
                    void * t76 = GM_LD(void *, (((uint8_t *)t75) + 40));
                    uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 40) + 8));
                    uint64_t t78 = gm_l2;
                    uint64_t x81 = t78;
                    uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 33, 28);
                    uint64_t t82 = r79;
                    if ((uintptr_t)t82 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t82, t77, gm_srct4c97p4hek1p, 33, 18);
                    gm_t9qkh0rsooc8d t83;
                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)59ULL));
                    gm_t3fcbuehh3bs2 t84 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t76) + (uintptr_t)t82 * 48));
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&t84) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)8ULL));
                    if (t86) {
                        gm_t9qkh0rsooc8d t87 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t84) + 8));
                        t86 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t87), ((uint8_t *)&t83));
                    }
                    uint8_t t88 = (uint8_t)(t86);
                    if (!t88) {
                        goto gm_lb2;
                    }
                }
                void * t89 = gm_l0;
                uint64_t t90 = gm_l1;
                gm_b0_1 t91 = gm_f_lex_field_index_pf905g6_s8bq5vr((void *)NULL, cx, NULL, t89, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_th2lqbo77pvsc t92;
        memset(&t92, 0, sizeof t92);
        gm_l3 = t92;
        memset(&gm_l4, 0, sizeof gm_l4);
        gm_l5 = ((uint32_t)10ULL);
        void * t93 = gm_l0;
        void * t94 = GM_LD(void *, (((uint8_t *)t93) + 8));
        uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)t93) + 8) + 8));
        uint64_t t96 = gm_l1;
        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_srct4c97p4hek1p, 42, 8);
        uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)t94) + (uintptr_t)t96 * 1));
        uint8_t t98 = ((t97 == ((uint8_t)48ULL)));
        if (t98) {
            {
                {
                    void * t99 = gm_l0;
                    gm_tqs5p4n2tq19v t100 = gm_f_peek_at_74p8lkq(t99, ((uint64_t)1ULL));
                    gm_l25 = t100;
                    uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l25))[1] != 0);
                    if (!t101) {
                        goto gm_lb4;
                    }
                    uint8_t t102 = GM_LD(uint8_t, ((uint8_t *)&gm_l25));
                    gm_l6 = t102;
                    uint8_t t103 = gm_l6;
                    gm_t4q2b5ibsrdik t104;
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)120ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 1), ((uint8_t)111ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 2), ((uint8_t)98ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 3), ((uint8_t)88ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 4), ((uint8_t)79ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 5), ((uint8_t)66ULL));
                    uint8_t t105 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 0, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 1, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 2, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 3, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 4, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 5, ((uint8_t *)&t103))) t105 = 1;
                    uint8_t t106 = (uint8_t)(t105);
                    if (t106) {
                        uint8_t t107 = gm_l6;
                        uint8_t t108 = (uint8_t)(t107 | ((uint8_t)32ULL));
                        gm_l7 = t108;
                        uint8_t t109 = gm_l6;
                        uint8_t t110 = (t109 < ((uint8_t)97ULL));
                        if (t110) {
                            {
                                {
                                    uint8_t t111 = gm_l7;
                                    uint8_t t112 = ((t111 == ((uint8_t)120ULL)));
                                    if (!t112) {
                                        goto gm_lb6;
                                    }
                                    gm_b16_8 t113;
                                    GM_ST(void *, (uint8_t *)&t113, (void *)(gm_se4629k8oa1uo));
                                    GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
                                    gm_l8 = t113;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    uint8_t t114 = gm_l7;
                                    uint8_t t115 = ((t114 == ((uint8_t)111ULL)));
                                    if (!t115) {
                                        goto gm_lb7;
                                    }
                                    gm_b16_8 t116;
                                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_se0f2jka437t4));
                                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(1));
                                    gm_l8 = t116;
                                    goto gm_lb5;
                                }
gm_lb7:;
                                {
                                    gm_b16_8 t117;
                                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s50pmptf3idds));
                                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(1));
                                    gm_l8 = t117;
                                    goto gm_lb5;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 47, 31);
                            }
gm_lb5:;
                            {
                                gm_b16_8 t118 = gm_l8;
                                gm_tnpifv20irnph t119;
                                GM_ST(gm_b16_8, ((uint8_t *)&t119 + 0), t118);
                                gm_b16_8 t120 = gm_f_format_g6sh9k2_s8bq5vr((void *)NULL, cx, NULL, t119);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                                gm_th2lqbo77pvsc t122;
                                GM_ST(uint8_t, (uint8_t *)&t122 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t122 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t122 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t122), t121);
                                ((uint8_t *)&t122)[16] = 1;
                                gm_l3 = t122;
                            }
                            {
                                gm_b16_8 t123 = gm_l8;
                                gm_tnpifv20irnph t124;
                                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t123);
                                gm_b16_8 t125 = gm_f_format_78j0ecp_s8bq5vr((void *)NULL, cx, NULL, t124);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t126);
                                ((uint8_t *)&gm_l4)[16] = 1;
                            }
                        }
                        void * t127 = gm_l0;
                        void * t128 = gm_l0;
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)2ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 55, 17);
                        uint64_t t132 = r130;
                        GM_ST(uint64_t, (((uint8_t *)t127) + 24), t132);
                        {
                            {
                                uint8_t t133 = gm_l7;
                                uint8_t t134 = ((t133 == ((uint8_t)120ULL)));
                                if (!t134) {
                                    goto gm_lb10;
                                }
                                gm_l26 = ((uint32_t)16ULL);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t135 = gm_l7;
                                uint8_t t136 = ((t135 == ((uint8_t)111ULL)));
                                if (!t136) {
                                    goto gm_lb11;
                                }
                                gm_l26 = ((uint32_t)8ULL);
                                goto gm_lb9;
                            }
gm_lb11:;
                            {
                                gm_l26 = ((uint32_t)2ULL);
                                goto gm_lb9;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 56, 25);
                        }
gm_lb9:;
                        uint32_t t137 = gm_l26;
                        gm_l5 = t137;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
    {
        void * t138 = gm_l0;
        uint32_t t139 = gm_l5;
        void * t140 = (void *)((uint8_t *)&gm_l3);
        gm_t2lqu8jsj511d t141 = gm_f_scan_digits_jhpsv6j_s8bq5vr((void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t141;
        {
            {
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t143 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint8_t t144 = ((t142 == t143));
                if (!t144) {
                    goto gm_lb14;
                }
                {
                    {
                        uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t145) {
                            goto gm_lb16;
                        }
                        gm_l27 = ((uint8_t)1);
                        goto gm_lb15;
                    }
gm_lb16:;
                    {
                        gm_l27 = ((uint8_t)0);
                        goto gm_lb15;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 66, 39);
                }
gm_lb15:;
                uint8_t t146 = gm_l27;
                if (!t146) {
                    goto gm_lb14;
                }
                {
                    uint32_t t147 = gm_l5;
                    gm_b16_8 t148 = gm_f_radix_name_5kts8t0(t147);
                    void * t149 = gm_l0;
                    void * t150 = GM_LD(void *, (((uint8_t *)t149) + 8));
                    uint64_t t151 = GM_LD(uint64_t, ((((uint8_t *)t149) + 8) + 8));
                    uint64_t t152 = gm_l1;
                    void * t153 = gm_l0;
                    uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)t153) + 24));
                    uint64_t t155 = (uintptr_t)t152;
                    uint64_t t156 = (uintptr_t)t154;
                    if (t155 > t156 || t156 > (uintptr_t)t151) gm_trap_slice(t155, t156, t151, gm_srct4c97p4hek1p, 67, 78);
                    uint64_t t157 = ((uintptr_t)t154) - (uintptr_t)t152;
                    gm_b16_8 t158;
                    GM_ST(void *, (uint8_t *)&t158, (void *)(((uint8_t *)t150 + (uintptr_t)t152 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(t157));
                    gm_t6j6smj7qoctu t159;
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t148);
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 16), t158);
                    gm_b16_8 t160 = gm_f_format_b6aggpq_s8bq5vr((void *)NULL, cx, NULL, &t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                    gm_th2lqbo77pvsc t162;
                    GM_ST(uint8_t, (uint8_t *)&t162 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&t162 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t162 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t162), t161);
                    ((uint8_t *)&t162)[16] = 1;
                    gm_l3 = t162;
                }
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
        {
            {
                uint32_t t163 = gm_l5;
                uint8_t t164 = ((t163 == ((uint32_t)10ULL)));
                if (!t164) {
                    goto gm_lb19;
                }
                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t166 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint64_t x169 = t165;
                uint64_t r167 = (uint64_t)(x169 - t166); bool o168 = r167 > x169;
                if (o168) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 69, 24);
                uint64_t t170 = r167;
                uint8_t t171 = (t170 > ((uint64_t)1ULL));
                if (!t171) {
                    goto gm_lb19;
                }
                void * t172 = gm_l0;
                void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
                uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 8) + 8));
                uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srct4c97p4hek1p, 69, 58);
                uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)t173) + (uintptr_t)t175 * 1));
                uint8_t t177 = ((t176 == ((uint8_t)48ULL)));
                if (!t177) {
                    goto gm_lb19;
                }
                {
                    {
                        uint8_t t178 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t178) {
                            goto gm_lb21;
                        }
                        gm_l28 = ((uint8_t)1);
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        gm_l28 = ((uint8_t)0);
                        goto gm_lb20;
                    }
gm_lb22:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 69, 89);
                }
gm_lb20:;
                uint8_t t179 = gm_l28;
                if (!t179) {
                    goto gm_lb19;
                }
                gm_b16_8 t180;
                GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sfd839bbgsa7s));
                GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(62));
                gm_th2lqbo77pvsc t181;
                GM_ST(uint8_t, (uint8_t *)&t181 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t181 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t181 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t181), t180);
                ((uint8_t *)&t181)[16] = 1;
                gm_l3 = t181;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
    }
    {
        memset(&gm_l10, 0, sizeof gm_l10);
        gm_t913bb735pvt5 t182;
        memset(&t182, 0, sizeof t182);
        gm_l11 = t182;
        {
            {
                uint32_t t183 = gm_l5;
                gm_tcc1rq4n1avb2 t184;
                GM_ST(uint32_t, ((uint8_t *)&t184 + 0), ((uint32_t)10ULL));
                GM_ST(uint32_t, ((uint8_t *)&t184 + 4), ((uint32_t)16ULL));
                uint8_t t185 = 0;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 0, ((uint8_t *)&t183))) t185 = 1;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 4, ((uint8_t *)&t183))) t185 = 1;
                uint8_t t186 = (uint8_t)(t185);
                if (!t186) {
                    goto gm_lb24;
                }
                void * t187 = gm_l0;
                gm_tqs5p4n2tq19v t188 = gm_f_peek_72bostn(t187);
                gm_tqs5p4n2tq19v t189;
                GM_ST(uint8_t, ((uint8_t *)&t189), ((uint8_t)46ULL));
                ((uint8_t *)&t189)[1] = 1;
                uint8_t t190 = (gm_eqb44cb3cf1n(((uint8_t *)&t188), ((uint8_t *)&t189)));
                if (!t190) {
                    goto gm_lb24;
                }
                void * t191 = gm_l0;
                uint32_t t192 = gm_l5;
                void * t193 = gm_l0;
                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)t193) + 24));
                uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                if (o196) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 76, 78);
                uint64_t t197 = r195;
                uint8_t t198 = gm_f_fraction_follows_ivbj04h(t191, t192, t197);
                if (!t198) {
                    goto gm_lb24;
                }
                void * t199 = gm_l0;
                void * t200 = gm_l0;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)t200) + 24));
                uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                if (o203) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 77, 9);
                uint64_t t204 = r202;
                GM_ST(uint64_t, (((uint8_t *)t199) + 24), t204);
                void * t205 = gm_l0;
                uint32_t t206 = gm_l5;
                void * t207 = (void *)((uint8_t *)&gm_l3);
                gm_t2lqu8jsj511d t208 = gm_f_scan_digits_jhpsv6j_s8bq5vr((void *)NULL, cx, NULL, t205, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
                GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l10), t208);
                ((uint8_t *)&gm_l10)[16] = 1;
                goto gm_lb23;
            }
gm_lb24:;
        }
gm_lb23:;
        uint32_t t209 = gm_l5;
        uint8_t t210 = ((t209 == ((uint32_t)10ULL)));
        if (t210) {
            void * t211 = gm_l0;
            gm_b16_8 t212;
            GM_ST(void *, (uint8_t *)&t212, (void *)(gm_su7ft5rc766n4));
            GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(2));
            uint8_t t213 = gm_f_at_exponent_qp4713f(t211, t212);
            if (t213) {
                void * t214 = gm_l0;
                void * t215 = (void *)((uint8_t *)&gm_l3);
                int64_t t216 = gm_f_scan_exponent_20o8k8o_s8bq5vr((void *)NULL, cx, NULL, t214, t215);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t913bb735pvt5 t217;
                GM_ST(uint8_t, (uint8_t *)&t217 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t217 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t217 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t217), t216);
                ((uint8_t *)&t217)[8] = 1;
                gm_l11 = t217;
            }
        } else {
            uint32_t t218 = gm_l5;
            uint8_t t219 = ((t218 == ((uint32_t)16ULL)));
            if (t219) {
                void * t220 = gm_l0;
                gm_b16_8 t221;
                GM_ST(void *, (uint8_t *)&t221, (void *)(gm_s15p9kmrsfogp));
                GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(1));
                uint8_t t222 = gm_f_at_exponent_qp4713f(t220, t221);
                if (t222) {
                    void * t223 = gm_l0;
                    void * t224 = (void *)((uint8_t *)&gm_l3);
                    int64_t t225 = gm_f_scan_exponent_20o8k8o_s8bq5vr((void *)NULL, cx, NULL, t223, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t913bb735pvt5 t226;
                    GM_ST(uint8_t, (uint8_t *)&t226 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t226 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t226 + 12, 0);
                    GM_ST(int64_t, ((uint8_t *)&t226), t225);
                    ((uint8_t *)&t226)[8] = 1;
                    gm_l11 = t226;
                } else {
                    {
                        {
                            {
                                {
                                    uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                                    if (t227) {
                                        goto gm_lb28;
                                    }
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb27;
                                }
gm_lb29:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 19);
                            }
gm_lb27:;
                            uint8_t t228 = gm_l29;
                            if (!t228) {
                                goto gm_lb26;
                            }
                            {
                                {
                                    uint8_t t229 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                    if (t229) {
                                        goto gm_lb31;
                                    }
                                    gm_l30 = ((uint8_t)1);
                                    goto gm_lb30;
                                }
gm_lb31:;
                                {
                                    gm_l30 = ((uint8_t)0);
                                    goto gm_lb30;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 45);
                            }
gm_lb30:;
                            uint8_t t230 = gm_l30;
                            if (!t230) {
                                goto gm_lb26;
                            }
                            gm_b16_8 t231;
                            GM_ST(void *, (uint8_t *)&t231, (void *)(gm_s5frmv5tebja4));
                            GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(49));
                            gm_th2lqbo77pvsc t232;
                            GM_ST(uint8_t, (uint8_t *)&t232 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t232 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t232 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t232), t231);
                            ((uint8_t *)&t232)[16] = 1;
                            gm_l3 = t232;
                            goto gm_lb25;
                        }
gm_lb26:;
                    }
gm_lb25:;
                }
            }
        }
    }
    {
        gm_l12 = ((uint8_t)0);
        {
            {
                uint32_t t233 = gm_l5;
                uint8_t t234 = ((t233 == ((uint32_t)10ULL)));
                if (!t234) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t235 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                        if (t235) {
                            goto gm_lb36;
                        }
                        gm_l31 = ((uint8_t)1);
                        goto gm_lb35;
                    }
gm_lb36:;
                    {
                        gm_l31 = ((uint8_t)0);
                        goto gm_lb35;
                    }
gm_lb37:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 24);
                }
gm_lb35:;
                uint8_t t236 = gm_l31;
                if (!t236) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t237 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                        if (t237) {
                            goto gm_lb39;
                        }
                        gm_l32 = ((uint8_t)1);
                        goto gm_lb38;
                    }
gm_lb39:;
                    {
                        gm_l32 = ((uint8_t)0);
                        goto gm_lb38;
                    }
gm_lb40:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 46);
                }
gm_lb38:;
                uint8_t t238 = gm_l32;
                if (!t238) {
                    goto gm_lb34;
                }
                void * t239 = gm_l0;
                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)t239) + 24));
                gm_l13 = t240;
                void * t241 = gm_l0;
                gm_b16_8 t242 = gm_f_scan_ident_h1b2n4u(t241);
                gm_taari1s0m51a7 t243 = gm_f_float_suffix_lh8qbg0(t242);
                gm_l34 = t243;
                {
                    {
                        uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                        if (t244) {
                            goto gm_lb42;
                        }
                        gm_l33 = ((uint8_t)0);
                        goto gm_lb41;
                    }
gm_lb42:;
                    {
                        gm_l33 = ((uint8_t)1);
                        goto gm_lb41;
                    }
gm_lb43:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 93, 27);
                }
gm_lb41:;
                uint8_t t245 = gm_l33;
                gm_l12 = t245;
                void * t246 = gm_l0;
                uint64_t t247 = gm_l13;
                GM_ST(uint64_t, (((uint8_t *)t246) + 24), t247);
                goto gm_lb33;
            }
gm_lb34:;
        }
gm_lb33:;
        {
            {
                uint8_t t248 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (t248) {
                    goto gm_lb45;
                }
                gm_l37 = ((uint8_t)0);
                goto gm_lb44;
            }
gm_lb45:;
            {
                gm_l37 = ((uint8_t)1);
                goto gm_lb44;
            }
gm_lb46:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 17);
        }
gm_lb44:;
        uint8_t t249 = gm_l37;
        if (t249) {
            gm_l36 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t250 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (t250) {
                        goto gm_lb48;
                    }
                    gm_l38 = ((uint8_t)0);
                    goto gm_lb47;
                }
gm_lb48:;
                {
                    gm_l38 = ((uint8_t)1);
                    goto gm_lb47;
                }
gm_lb49:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 42);
            }
gm_lb47:;
            uint8_t t251 = gm_l38;
            gm_l36 = t251;
        }
    }
    {
        uint8_t t252 = gm_l36;
        if (t252) {
            gm_l35 = ((uint8_t)1);
        } else {
            uint8_t t253 = gm_l12;
            gm_l35 = t253;
        }
        uint8_t t254 = gm_l35;
        gm_l14 = t254;
        void * t255 = gm_l0;
        gm_b16_8 t256 = gm_f_scan_ident_h1b2n4u(t255);
        gm_l15 = t256;
        gm_t46lmulm8gaj3 t257;
        memset(&t257, 0, sizeof t257);
        gm_l16 = t257;
        gm_taari1s0m51a7 t258;
        memset(&t258, 0, sizeof t258);
        gm_l17 = t258;
        uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
        uint8_t t260 = ((t259 == ((uint64_t)0ULL)));
        if (t260) {
        } else {
            uint8_t t261 = gm_l14;
            if (t261) {
                gm_b16_8 t262 = gm_l15;
                gm_taari1s0m51a7 t263 = gm_f_float_suffix_lh8qbg0(t262);
                gm_l17 = t263;
                {
                    {
                        {
                            {
                                uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l17))[1] != 0);
                                if (t264) {
                                    goto gm_lb53;
                                }
                                gm_l39 = ((uint8_t)1);
                                goto gm_lb52;
                            }
gm_lb53:;
                            {
                                gm_l39 = ((uint8_t)0);
                                goto gm_lb52;
                            }
gm_lb54:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 12);
                        }
gm_lb52:;
                        uint8_t t265 = gm_l39;
                        if (!t265) {
                            goto gm_lb51;
                        }
                        {
                            {
                                uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t266) {
                                    goto gm_lb56;
                                }
                                gm_l40 = ((uint8_t)1);
                                goto gm_lb55;
                            }
gm_lb56:;
                            {
                                gm_l40 = ((uint8_t)0);
                                goto gm_lb55;
                            }
gm_lb57:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 34);
                        }
gm_lb55:;
                        uint8_t t267 = gm_l40;
                        if (!t267) {
                            goto gm_lb51;
                        }
                        gm_b16_8 t268 = gm_l15;
                        gm_tnpifv20irnph t269;
                        GM_ST(gm_b16_8, ((uint8_t *)&t269 + 0), t268);
                        gm_b16_8 t270 = gm_f_format_convcvp_s8bq5vr((void *)NULL, cx, NULL, t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                        gm_th2lqbo77pvsc t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t272 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t272), t271);
                        ((uint8_t *)&t272)[16] = 1;
                        gm_l3 = t272;
                        goto gm_lb50;
                    }
gm_lb51:;
                }
gm_lb50:;
            } else {
                gm_b16_8 t273 = gm_l15;
                gm_f_int_suffix_j594l00_s8bq5vr((void *)&gm_l41, (void *)NULL, cx, NULL, t273);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t274 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (t274) {
                            goto gm_lb59;
                        }
                        gm_b16_8 t275 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                        gm_l18 = t275;
                        {
                            {
                                uint8_t t276 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t276) {
                                    goto gm_lb61;
                                }
                                gm_l42 = ((uint8_t)1);
                                goto gm_lb60;
                            }
gm_lb61:;
                            {
                                gm_l42 = ((uint8_t)0);
                                goto gm_lb60;
                            }
gm_lb62:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 112, 20);
                        }
gm_lb60:;
                        uint8_t t277 = gm_l42;
                        if (t277) {
                            gm_b16_8 t278 = gm_l18;
                            gm_th2lqbo77pvsc t279;
                            GM_ST(uint8_t, (uint8_t *)&t279 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t279 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t279 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279), t278);
                            ((uint8_t *)&t279)[16] = 1;
                            gm_l3 = t279;
                        }
                        goto gm_lb58;
                    }
gm_lb59:;
                    {
                        uint8_t t280 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (!t280) {
                            goto gm_lb63;
                        }
                        gm_tj2m9dbh1ekv6 t281 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&gm_l41) + 8));
                        gm_l19 = t281;
                        gm_tj2m9dbh1ekv6 t282 = gm_l19;
                        gm_t46lmulm8gaj3 t283;
                        GM_ST(uint8_t, (uint8_t *)&t283 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t283 + 10, 0);
                        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t283), t282);
                        ((uint8_t *)&t283)[8] = 1;
                        gm_l16 = t283;
                        goto gm_lb58;
                    }
gm_lb63:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 110, 9);
                }
gm_lb58:;
            }
        }
    }
    {
        {
            {
                uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                if (!t284) {
                    goto gm_lb65;
                }
                gm_b16_8 t285 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_l20 = t285;
                {
                    void * t286 = gm_l0;
                    uint64_t t287 = gm_l1;
                    void * t288 = gm_l0;
                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)t288) + 24));
                    gm_tl874t2atnlh3 t290 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t286, t287, t289));
                    gm_b16_8 t291 = gm_l20;
                    gm_t4gut2c9fj1kt t292;
                    gm_f_error_s6hn871_s8bq5vr((void *)&t292, (void *)NULL, cx, NULL, t290, t291);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t292;
                }
                {
                    {
                        uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
                        if (!t293) {
                            goto gm_lb67;
                        }
                        gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_l22 = t294;
                        void * t295 = (void *)((uint8_t *)&F.l21);
                        gm_b16_8 t296 = gm_l22;
                        gm_tnpifv20irnph t297;
                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t296);
                        gm_b16_8 t298 = gm_f_format_ooibcq2_s8bq5vr((void *)NULL, cx, NULL, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                        void * t300 = gm_l0;
                        uint64_t t301 = gm_l1;
                        uint64_t t302 = gm_l1;
                        uint64_t r303; bool o304 = __builtin_add_overflow(t302, ((uint64_t)2ULL), &r303);
                        if (o304) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 120, 81);
                        uint64_t t305 = r303;
                        gm_tl874t2atnlh3 t306 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t300, t301, t305));
                        gm_b16_8 t307 = gm_l22;
                        gm_b0_1 t308 = gm_f_add_fix_0gkcr4c_s8bq5vr((void *)NULL, cx, NULL, t295, t299, t306, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb66;
                    }
gm_lb67:;
                }
gm_lb66:;
                {
                    void * t309 = gm_l0;
                    void * t310 = GM_LD(void *, (((uint8_t *)t309) + 32));
                    gm_b0_1 t311 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t310, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l21)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb64;
            }
gm_lb65:;
        }
gm_lb64:;
        uint8_t t312 = gm_l14;
        if (t312) {
            {
                void * t313 = gm_l0;
                uint32_t t314 = gm_l5;
                gm_t2lqu8jsj511d t315 = gm_l9;
                uint8_t t316 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                gm_tc70a9dbbmgkg t317 = GM_LD(gm_tc70a9dbbmgkg, ((uint8_t *)&gm_l10));
                if (t316) {
                    int64_t t318 = GM_LD(int64_t, ((uint8_t *)&gm_l11));
                    gm_l43 = t318;
                } else {
                    gm_l43 = ((int64_t)0LL);
                }
                int64_t t319 = gm_l43;
                gm_f_float_value_ip18r0p_s8bq5vr((void *)&F.l23, (void *)NULL, cx, NULL, t313, t314, t315, &t317, t319);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t320 = gm_l0;
                gm_taari1s0m51a7 t321 = gm_l17;
                gm_t5sshbe29di0m t322 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l23));
                gm_ttiv0pq08sptj t323;
                GM_ST(uint16_t, (uint8_t *)&t323 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&t323 + 100, 0);
                GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t323 + 0), t322);
                GM_ST(gm_taari1s0m51a7, ((uint8_t *)&t323 + 96), t321);
                void * t324 = gm_f_new_j2spmhj_s8bq5vr((void *)NULL, cx, NULL, &t323, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klutsknlgnh)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t325 = gm_l1;
                void * t326 = gm_l0;
                uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)t326) + 24));
                gm_t3fcbuehh3bs2 t328;
                GM_ST(uint8_t, (uint8_t *)&t328 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t328 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t328 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t328 + 8), t324);
                gm_b0_1 t329 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t320, &t328, t325, t327);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        } else {
            {
                void * t330 = gm_l0;
                gm_t2lqu8jsj511d t331 = gm_l9;
                uint32_t t332 = gm_l5;
                gm_f_int_value_cnmrbr4_s8bq5vr((void *)&F.l24, (void *)NULL, cx, NULL, t330, t331, t332);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t333 = gm_l0;
                gm_t46lmulm8gaj3 t334 = gm_l16;
                gm_tbil905j7kv47 t335 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l24));
                gm_t4deu3b7rqgg6 t336;
                GM_ST(uint8_t, (uint8_t *)&t336 + 61, 0);
                GM_ST(uint16_t, (uint8_t *)&t336 + 62, 0);
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t336 + 0), t335);
                GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t336 + 48), t334);
                GM_ST(uint8_t, ((uint8_t *)&t336 + 60), ((uint8_t)0));
                void * t337 = gm_f_new_q1fs5ps_s8bq5vr((void *)NULL, cx, NULL, &t336, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k65opt6g4vq)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t338 = gm_l1;
                void * t339 = gm_l0;
                uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)t339) + 24));
                gm_t3fcbuehh3bs2 t341;
                GM_ST(uint8_t, (uint8_t *)&t341 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t341 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t341 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t341 + 0), ((uint8_t)3ULL));
                GM_ST(void *, ((uint8_t *)&t341 + 8), t337);
                gm_b0_1 t342 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t333, &t341, t338, t340);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_number_9j9sdfi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_number_9j9sdfi F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* n */
    gm_th2lqbo77pvsc gm_l3; /* err */
    gm_th2lqbo77pvsc gm_l4; /* prefix_fix */
    uint32_t gm_l5; /* radix */
    uint8_t gm_l6; /* c */
    uint8_t gm_l7; /* lower */
    gm_b16_8 gm_l8; /* letter */
    gm_t2lqu8jsj511d gm_l9; /* int_part */
    gm_tc70a9dbbmgkg gm_l10; /* frac_part */
    gm_t913bb735pvt5 gm_l11; /* exp */
    uint8_t gm_l12; /* float_by_suffix */
    uint64_t gm_l13; /* at */
    uint8_t gm_l14; /* is_float */
    gm_b16_8 gm_l15; /* suffix */
    gm_t46lmulm8gaj3 gm_l16; /* int_sfx */
    gm_taari1s0m51a7 gm_l17; /* float_sfx */
    gm_b16_8 gm_l18; /* message */
    gm_tj2m9dbh1ekv6 gm_l19; /* s */
    gm_b16_8 gm_l20; /* message */
    gm_b16_8 gm_l22; /* p */
    GM_STACK_CHECK(&F, 2782u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l25;
    uint32_t gm_l26;
    uint8_t gm_l27;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    uint8_t gm_l33;
    gm_taari1s0m51a7 gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    uint8_t gm_l38;
    uint8_t gm_l39;
    uint8_t gm_l40;
    gm_tij245bdr7emd gm_l41;
    uint8_t gm_l42;
    int64_t gm_l43;
    {
        void * t69 = gm_l0;
        uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
        gm_l1 = t70;
        void * t71 = gm_l0;
        uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t71) + 40) + 8));
        gm_l2 = t72;
        {
            {
                uint64_t t73 = gm_l2;
                uint8_t t74 = (t73 > ((uint64_t)0ULL));
                if (!t74) {
                    goto gm_lb2;
                }
                {
                    void * t75 = gm_l0;
                    void * t76 = GM_LD(void *, (((uint8_t *)t75) + 40));
                    uint64_t t77 = GM_LD(uint64_t, ((((uint8_t *)t75) + 40) + 8));
                    uint64_t t78 = gm_l2;
                    uint64_t x81 = t78;
                    uint64_t r79 = (uint64_t)(x81 - ((uint64_t)1ULL)); bool o80 = r79 > x81;
                    if (o80) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 33, 28);
                    uint64_t t82 = r79;
                    if ((uintptr_t)t82 >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)t82, t77, gm_srct4c97p4hek1p, 33, 18);
                    gm_t9qkh0rsooc8d t83;
                    GM_ST(uint8_t, ((uint8_t *)&t83 + 0), ((uint8_t)59ULL));
                    gm_t3fcbuehh3bs2 t84 = GM_LD(gm_t3fcbuehh3bs2, (((uint8_t *)t76) + (uintptr_t)t82 * 48));
                    uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&t84) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)8ULL));
                    if (t86) {
                        gm_t9qkh0rsooc8d t87 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&t84) + 8));
                        t86 = (uint8_t)gm_eqv3tj1pu43g(((uint8_t *)&t87), ((uint8_t *)&t83));
                    }
                    uint8_t t88 = (uint8_t)(t86);
                    if (!t88) {
                        goto gm_lb2;
                    }
                }
                void * t89 = gm_l0;
                uint64_t t90 = gm_l1;
                gm_b0_1 t91 = gm_f_lex_field_index_pf905g6_sso7d0d((void *)NULL, cx, NULL, t89, t90);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb2:;
        }
gm_lb1:;
        gm_th2lqbo77pvsc t92;
        memset(&t92, 0, sizeof t92);
        gm_l3 = t92;
        memset(&gm_l4, 0, sizeof gm_l4);
        gm_l5 = ((uint32_t)10ULL);
        void * t93 = gm_l0;
        void * t94 = GM_LD(void *, (((uint8_t *)t93) + 8));
        uint64_t t95 = GM_LD(uint64_t, ((((uint8_t *)t93) + 8) + 8));
        uint64_t t96 = gm_l1;
        if ((uintptr_t)t96 >= (uintptr_t)(t95)) gm_trap_index((uintptr_t)t96, t95, gm_srct4c97p4hek1p, 42, 8);
        uint8_t t97 = GM_LD(uint8_t, (((uint8_t *)t94) + (uintptr_t)t96 * 1));
        uint8_t t98 = ((t97 == ((uint8_t)48ULL)));
        if (t98) {
            {
                {
                    void * t99 = gm_l0;
                    gm_tqs5p4n2tq19v t100 = gm_f_peek_at_74p8lkq(t99, ((uint64_t)1ULL));
                    gm_l25 = t100;
                    uint8_t t101 = (uint8_t)((((uint8_t *)&gm_l25))[1] != 0);
                    if (!t101) {
                        goto gm_lb4;
                    }
                    uint8_t t102 = GM_LD(uint8_t, ((uint8_t *)&gm_l25));
                    gm_l6 = t102;
                    uint8_t t103 = gm_l6;
                    gm_t4q2b5ibsrdik t104;
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)120ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 1), ((uint8_t)111ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 2), ((uint8_t)98ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 3), ((uint8_t)88ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 4), ((uint8_t)79ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 5), ((uint8_t)66ULL));
                    uint8_t t105 = 0;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 0, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 1, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 2, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 3, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 4, ((uint8_t *)&t103))) t105 = 1;
                    if (gm_eqjmccqdb90f(((uint8_t *)&t104) + 5, ((uint8_t *)&t103))) t105 = 1;
                    uint8_t t106 = (uint8_t)(t105);
                    if (t106) {
                        uint8_t t107 = gm_l6;
                        uint8_t t108 = (uint8_t)(t107 | ((uint8_t)32ULL));
                        gm_l7 = t108;
                        uint8_t t109 = gm_l6;
                        uint8_t t110 = (t109 < ((uint8_t)97ULL));
                        if (t110) {
                            {
                                {
                                    uint8_t t111 = gm_l7;
                                    uint8_t t112 = ((t111 == ((uint8_t)120ULL)));
                                    if (!t112) {
                                        goto gm_lb6;
                                    }
                                    gm_b16_8 t113;
                                    GM_ST(void *, (uint8_t *)&t113, (void *)(gm_se4629k8oa1uo));
                                    GM_ST(uintptr_t, (uint8_t *)&t113 + 8, (uintptr_t)(1));
                                    gm_l8 = t113;
                                    goto gm_lb5;
                                }
gm_lb6:;
                                {
                                    uint8_t t114 = gm_l7;
                                    uint8_t t115 = ((t114 == ((uint8_t)111ULL)));
                                    if (!t115) {
                                        goto gm_lb7;
                                    }
                                    gm_b16_8 t116;
                                    GM_ST(void *, (uint8_t *)&t116, (void *)(gm_se0f2jka437t4));
                                    GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(1));
                                    gm_l8 = t116;
                                    goto gm_lb5;
                                }
gm_lb7:;
                                {
                                    gm_b16_8 t117;
                                    GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s50pmptf3idds));
                                    GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(1));
                                    gm_l8 = t117;
                                    goto gm_lb5;
                                }
gm_lb8:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 47, 31);
                            }
gm_lb5:;
                            {
                                gm_b16_8 t118 = gm_l8;
                                gm_tnpifv20irnph t119;
                                GM_ST(gm_b16_8, ((uint8_t *)&t119 + 0), t118);
                                gm_b16_8 t120 = gm_f_format_g6sh9k2_sso7d0d((void *)NULL, cx, NULL, t119);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t121 = GM_LD(gm_b16_8, ((uint8_t *)&t120));
                                gm_th2lqbo77pvsc t122;
                                GM_ST(uint8_t, (uint8_t *)&t122 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t122 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t122 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t122), t121);
                                ((uint8_t *)&t122)[16] = 1;
                                gm_l3 = t122;
                            }
                            {
                                gm_b16_8 t123 = gm_l8;
                                gm_tnpifv20irnph t124;
                                GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t123);
                                gm_b16_8 t125 = gm_f_format_78j0ecp_sso7d0d((void *)NULL, cx, NULL, t124);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
                                GM_ST(uint8_t, (uint8_t *)&gm_l4 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l4 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l4 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l4), t126);
                                ((uint8_t *)&gm_l4)[16] = 1;
                            }
                        }
                        void * t127 = gm_l0;
                        void * t128 = gm_l0;
                        uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)t128) + 24));
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)2ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 55, 17);
                        uint64_t t132 = r130;
                        GM_ST(uint64_t, (((uint8_t *)t127) + 24), t132);
                        {
                            {
                                uint8_t t133 = gm_l7;
                                uint8_t t134 = ((t133 == ((uint8_t)120ULL)));
                                if (!t134) {
                                    goto gm_lb10;
                                }
                                gm_l26 = ((uint32_t)16ULL);
                                goto gm_lb9;
                            }
gm_lb10:;
                            {
                                uint8_t t135 = gm_l7;
                                uint8_t t136 = ((t135 == ((uint8_t)111ULL)));
                                if (!t136) {
                                    goto gm_lb11;
                                }
                                gm_l26 = ((uint32_t)8ULL);
                                goto gm_lb9;
                            }
gm_lb11:;
                            {
                                gm_l26 = ((uint32_t)2ULL);
                                goto gm_lb9;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 56, 25);
                        }
gm_lb9:;
                        uint32_t t137 = gm_l26;
                        gm_l5 = t137;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
    {
        void * t138 = gm_l0;
        uint32_t t139 = gm_l5;
        void * t140 = (void *)((uint8_t *)&gm_l3);
        gm_t2lqu8jsj511d t141 = gm_f_scan_digits_jhpsv6j_sso7d0d((void *)NULL, cx, NULL, t138, t139, t140);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t141;
        {
            {
                uint64_t t142 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t143 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint8_t t144 = ((t142 == t143));
                if (!t144) {
                    goto gm_lb14;
                }
                {
                    {
                        uint8_t t145 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t145) {
                            goto gm_lb16;
                        }
                        gm_l27 = ((uint8_t)1);
                        goto gm_lb15;
                    }
gm_lb16:;
                    {
                        gm_l27 = ((uint8_t)0);
                        goto gm_lb15;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 66, 39);
                }
gm_lb15:;
                uint8_t t146 = gm_l27;
                if (!t146) {
                    goto gm_lb14;
                }
                {
                    uint32_t t147 = gm_l5;
                    gm_b16_8 t148 = gm_f_radix_name_5kts8t0(t147);
                    void * t149 = gm_l0;
                    void * t150 = GM_LD(void *, (((uint8_t *)t149) + 8));
                    uint64_t t151 = GM_LD(uint64_t, ((((uint8_t *)t149) + 8) + 8));
                    uint64_t t152 = gm_l1;
                    void * t153 = gm_l0;
                    uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)t153) + 24));
                    uint64_t t155 = (uintptr_t)t152;
                    uint64_t t156 = (uintptr_t)t154;
                    if (t155 > t156 || t156 > (uintptr_t)t151) gm_trap_slice(t155, t156, t151, gm_srct4c97p4hek1p, 67, 78);
                    uint64_t t157 = ((uintptr_t)t154) - (uintptr_t)t152;
                    gm_b16_8 t158;
                    GM_ST(void *, (uint8_t *)&t158, (void *)(((uint8_t *)t150 + (uintptr_t)t152 * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t158 + 8, (uintptr_t)(t157));
                    gm_t6j6smj7qoctu t159;
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 0), t148);
                    GM_ST(gm_b16_8, ((uint8_t *)&t159 + 16), t158);
                    gm_b16_8 t160 = gm_f_format_b6aggpq_sso7d0d((void *)NULL, cx, NULL, &t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t161 = GM_LD(gm_b16_8, ((uint8_t *)&t160));
                    gm_th2lqbo77pvsc t162;
                    GM_ST(uint8_t, (uint8_t *)&t162 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&t162 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&t162 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&t162), t161);
                    ((uint8_t *)&t162)[16] = 1;
                    gm_l3 = t162;
                }
                goto gm_lb13;
            }
gm_lb14:;
        }
gm_lb13:;
        {
            {
                uint32_t t163 = gm_l5;
                uint8_t t164 = ((t163 == ((uint32_t)10ULL)));
                if (!t164) {
                    goto gm_lb19;
                }
                uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t166 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                uint64_t x169 = t165;
                uint64_t r167 = (uint64_t)(x169 - t166); bool o168 = r167 > x169;
                if (o168) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 69, 24);
                uint64_t t170 = r167;
                uint8_t t171 = (t170 > ((uint64_t)1ULL));
                if (!t171) {
                    goto gm_lb19;
                }
                void * t172 = gm_l0;
                void * t173 = GM_LD(void *, (((uint8_t *)t172) + 8));
                uint64_t t174 = GM_LD(uint64_t, ((((uint8_t *)t172) + 8) + 8));
                uint64_t t175 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                if ((uintptr_t)t175 >= (uintptr_t)(t174)) gm_trap_index((uintptr_t)t175, t174, gm_srct4c97p4hek1p, 69, 58);
                uint8_t t176 = GM_LD(uint8_t, (((uint8_t *)t173) + (uintptr_t)t175 * 1));
                uint8_t t177 = ((t176 == ((uint8_t)48ULL)));
                if (!t177) {
                    goto gm_lb19;
                }
                {
                    {
                        uint8_t t178 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                        if (t178) {
                            goto gm_lb21;
                        }
                        gm_l28 = ((uint8_t)1);
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        gm_l28 = ((uint8_t)0);
                        goto gm_lb20;
                    }
gm_lb22:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 69, 89);
                }
gm_lb20:;
                uint8_t t179 = gm_l28;
                if (!t179) {
                    goto gm_lb19;
                }
                gm_b16_8 t180;
                GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sfd839bbgsa7s));
                GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(62));
                gm_th2lqbo77pvsc t181;
                GM_ST(uint8_t, (uint8_t *)&t181 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&t181 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&t181 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&t181), t180);
                ((uint8_t *)&t181)[16] = 1;
                gm_l3 = t181;
                goto gm_lb18;
            }
gm_lb19:;
        }
gm_lb18:;
    }
    {
        memset(&gm_l10, 0, sizeof gm_l10);
        gm_t913bb735pvt5 t182;
        memset(&t182, 0, sizeof t182);
        gm_l11 = t182;
        {
            {
                uint32_t t183 = gm_l5;
                gm_tcc1rq4n1avb2 t184;
                GM_ST(uint32_t, ((uint8_t *)&t184 + 0), ((uint32_t)10ULL));
                GM_ST(uint32_t, ((uint8_t *)&t184 + 4), ((uint32_t)16ULL));
                uint8_t t185 = 0;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 0, ((uint8_t *)&t183))) t185 = 1;
                if (gm_eq467d5cm1d5(((uint8_t *)&t184) + 4, ((uint8_t *)&t183))) t185 = 1;
                uint8_t t186 = (uint8_t)(t185);
                if (!t186) {
                    goto gm_lb24;
                }
                void * t187 = gm_l0;
                gm_tqs5p4n2tq19v t188 = gm_f_peek_72bostn(t187);
                gm_tqs5p4n2tq19v t189;
                GM_ST(uint8_t, ((uint8_t *)&t189), ((uint8_t)46ULL));
                ((uint8_t *)&t189)[1] = 1;
                uint8_t t190 = (gm_eqb44cb3cf1n(((uint8_t *)&t188), ((uint8_t *)&t189)));
                if (!t190) {
                    goto gm_lb24;
                }
                void * t191 = gm_l0;
                uint32_t t192 = gm_l5;
                void * t193 = gm_l0;
                uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)t193) + 24));
                uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                if (o196) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 76, 78);
                uint64_t t197 = r195;
                uint8_t t198 = gm_f_fraction_follows_ivbj04h(t191, t192, t197);
                if (!t198) {
                    goto gm_lb24;
                }
                void * t199 = gm_l0;
                void * t200 = gm_l0;
                uint64_t t201 = GM_LD(uint64_t, (((uint8_t *)t200) + 24));
                uint64_t r202; bool o203 = __builtin_add_overflow(t201, ((uint64_t)1ULL), &r202);
                if (o203) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 77, 9);
                uint64_t t204 = r202;
                GM_ST(uint64_t, (((uint8_t *)t199) + 24), t204);
                void * t205 = gm_l0;
                uint32_t t206 = gm_l5;
                void * t207 = (void *)((uint8_t *)&gm_l3);
                gm_t2lqu8jsj511d t208 = gm_f_scan_digits_jhpsv6j_sso7d0d((void *)NULL, cx, NULL, t205, t206, t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l10 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l10 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l10 + 20, 0);
                GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&gm_l10), t208);
                ((uint8_t *)&gm_l10)[16] = 1;
                goto gm_lb23;
            }
gm_lb24:;
        }
gm_lb23:;
        uint32_t t209 = gm_l5;
        uint8_t t210 = ((t209 == ((uint32_t)10ULL)));
        if (t210) {
            void * t211 = gm_l0;
            gm_b16_8 t212;
            GM_ST(void *, (uint8_t *)&t212, (void *)(gm_su7ft5rc766n4));
            GM_ST(uintptr_t, (uint8_t *)&t212 + 8, (uintptr_t)(2));
            uint8_t t213 = gm_f_at_exponent_qp4713f(t211, t212);
            if (t213) {
                void * t214 = gm_l0;
                void * t215 = (void *)((uint8_t *)&gm_l3);
                int64_t t216 = gm_f_scan_exponent_20o8k8o_sso7d0d((void *)NULL, cx, NULL, t214, t215);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t913bb735pvt5 t217;
                GM_ST(uint8_t, (uint8_t *)&t217 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t217 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t217 + 12, 0);
                GM_ST(int64_t, ((uint8_t *)&t217), t216);
                ((uint8_t *)&t217)[8] = 1;
                gm_l11 = t217;
            }
        } else {
            uint32_t t218 = gm_l5;
            uint8_t t219 = ((t218 == ((uint32_t)16ULL)));
            if (t219) {
                void * t220 = gm_l0;
                gm_b16_8 t221;
                GM_ST(void *, (uint8_t *)&t221, (void *)(gm_s15p9kmrsfogp));
                GM_ST(uintptr_t, (uint8_t *)&t221 + 8, (uintptr_t)(1));
                uint8_t t222 = gm_f_at_exponent_qp4713f(t220, t221);
                if (t222) {
                    void * t223 = gm_l0;
                    void * t224 = (void *)((uint8_t *)&gm_l3);
                    int64_t t225 = gm_f_scan_exponent_20o8k8o_sso7d0d((void *)NULL, cx, NULL, t223, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t913bb735pvt5 t226;
                    GM_ST(uint8_t, (uint8_t *)&t226 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t226 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t226 + 12, 0);
                    GM_ST(int64_t, ((uint8_t *)&t226), t225);
                    ((uint8_t *)&t226)[8] = 1;
                    gm_l11 = t226;
                } else {
                    {
                        {
                            {
                                {
                                    uint8_t t227 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                                    if (t227) {
                                        goto gm_lb28;
                                    }
                                    gm_l29 = ((uint8_t)0);
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    gm_l29 = ((uint8_t)1);
                                    goto gm_lb27;
                                }
gm_lb29:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 19);
                            }
gm_lb27:;
                            uint8_t t228 = gm_l29;
                            if (!t228) {
                                goto gm_lb26;
                            }
                            {
                                {
                                    uint8_t t229 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                    if (t229) {
                                        goto gm_lb31;
                                    }
                                    gm_l30 = ((uint8_t)1);
                                    goto gm_lb30;
                                }
gm_lb31:;
                                {
                                    gm_l30 = ((uint8_t)0);
                                    goto gm_lb30;
                                }
gm_lb32:;
                                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 85, 45);
                            }
gm_lb30:;
                            uint8_t t230 = gm_l30;
                            if (!t230) {
                                goto gm_lb26;
                            }
                            gm_b16_8 t231;
                            GM_ST(void *, (uint8_t *)&t231, (void *)(gm_s5frmv5tebja4));
                            GM_ST(uintptr_t, (uint8_t *)&t231 + 8, (uintptr_t)(49));
                            gm_th2lqbo77pvsc t232;
                            GM_ST(uint8_t, (uint8_t *)&t232 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t232 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t232 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t232), t231);
                            ((uint8_t *)&t232)[16] = 1;
                            gm_l3 = t232;
                            goto gm_lb25;
                        }
gm_lb26:;
                    }
gm_lb25:;
                }
            }
        }
    }
    {
        gm_l12 = ((uint8_t)0);
        {
            {
                uint32_t t233 = gm_l5;
                uint8_t t234 = ((t233 == ((uint32_t)10ULL)));
                if (!t234) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t235 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                        if (t235) {
                            goto gm_lb36;
                        }
                        gm_l31 = ((uint8_t)1);
                        goto gm_lb35;
                    }
gm_lb36:;
                    {
                        gm_l31 = ((uint8_t)0);
                        goto gm_lb35;
                    }
gm_lb37:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 24);
                }
gm_lb35:;
                uint8_t t236 = gm_l31;
                if (!t236) {
                    goto gm_lb34;
                }
                {
                    {
                        uint8_t t237 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                        if (t237) {
                            goto gm_lb39;
                        }
                        gm_l32 = ((uint8_t)1);
                        goto gm_lb38;
                    }
gm_lb39:;
                    {
                        gm_l32 = ((uint8_t)0);
                        goto gm_lb38;
                    }
gm_lb40:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 91, 46);
                }
gm_lb38:;
                uint8_t t238 = gm_l32;
                if (!t238) {
                    goto gm_lb34;
                }
                void * t239 = gm_l0;
                uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)t239) + 24));
                gm_l13 = t240;
                void * t241 = gm_l0;
                gm_b16_8 t242 = gm_f_scan_ident_h1b2n4u(t241);
                gm_taari1s0m51a7 t243 = gm_f_float_suffix_lh8qbg0(t242);
                gm_l34 = t243;
                {
                    {
                        uint8_t t244 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                        if (t244) {
                            goto gm_lb42;
                        }
                        gm_l33 = ((uint8_t)0);
                        goto gm_lb41;
                    }
gm_lb42:;
                    {
                        gm_l33 = ((uint8_t)1);
                        goto gm_lb41;
                    }
gm_lb43:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 93, 27);
                }
gm_lb41:;
                uint8_t t245 = gm_l33;
                gm_l12 = t245;
                void * t246 = gm_l0;
                uint64_t t247 = gm_l13;
                GM_ST(uint64_t, (((uint8_t *)t246) + 24), t247);
                goto gm_lb33;
            }
gm_lb34:;
        }
gm_lb33:;
        {
            {
                uint8_t t248 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
                if (t248) {
                    goto gm_lb45;
                }
                gm_l37 = ((uint8_t)0);
                goto gm_lb44;
            }
gm_lb45:;
            {
                gm_l37 = ((uint8_t)1);
                goto gm_lb44;
            }
gm_lb46:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 17);
        }
gm_lb44:;
        uint8_t t249 = gm_l37;
        if (t249) {
            gm_l36 = ((uint8_t)1);
        } else {
            {
                {
                    uint8_t t250 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                    if (t250) {
                        goto gm_lb48;
                    }
                    gm_l38 = ((uint8_t)0);
                    goto gm_lb47;
                }
gm_lb48:;
                {
                    gm_l38 = ((uint8_t)1);
                    goto gm_lb47;
                }
gm_lb49:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 96, 42);
            }
gm_lb47:;
            uint8_t t251 = gm_l38;
            gm_l36 = t251;
        }
    }
    {
        uint8_t t252 = gm_l36;
        if (t252) {
            gm_l35 = ((uint8_t)1);
        } else {
            uint8_t t253 = gm_l12;
            gm_l35 = t253;
        }
        uint8_t t254 = gm_l35;
        gm_l14 = t254;
        void * t255 = gm_l0;
        gm_b16_8 t256 = gm_f_scan_ident_h1b2n4u(t255);
        gm_l15 = t256;
        gm_t46lmulm8gaj3 t257;
        memset(&t257, 0, sizeof t257);
        gm_l16 = t257;
        gm_taari1s0m51a7 t258;
        memset(&t258, 0, sizeof t258);
        gm_l17 = t258;
        uint64_t t259 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
        uint8_t t260 = ((t259 == ((uint64_t)0ULL)));
        if (t260) {
        } else {
            uint8_t t261 = gm_l14;
            if (t261) {
                gm_b16_8 t262 = gm_l15;
                gm_taari1s0m51a7 t263 = gm_f_float_suffix_lh8qbg0(t262);
                gm_l17 = t263;
                {
                    {
                        {
                            {
                                uint8_t t264 = (uint8_t)((((uint8_t *)&gm_l17))[1] != 0);
                                if (t264) {
                                    goto gm_lb53;
                                }
                                gm_l39 = ((uint8_t)1);
                                goto gm_lb52;
                            }
gm_lb53:;
                            {
                                gm_l39 = ((uint8_t)0);
                                goto gm_lb52;
                            }
gm_lb54:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 12);
                        }
gm_lb52:;
                        uint8_t t265 = gm_l39;
                        if (!t265) {
                            goto gm_lb51;
                        }
                        {
                            {
                                uint8_t t266 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t266) {
                                    goto gm_lb56;
                                }
                                gm_l40 = ((uint8_t)1);
                                goto gm_lb55;
                            }
gm_lb56:;
                            {
                                gm_l40 = ((uint8_t)0);
                                goto gm_lb55;
                            }
gm_lb57:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 106, 34);
                        }
gm_lb55:;
                        uint8_t t267 = gm_l40;
                        if (!t267) {
                            goto gm_lb51;
                        }
                        gm_b16_8 t268 = gm_l15;
                        gm_tnpifv20irnph t269;
                        GM_ST(gm_b16_8, ((uint8_t *)&t269 + 0), t268);
                        gm_b16_8 t270 = gm_f_format_convcvp_sso7d0d((void *)NULL, cx, NULL, t269);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t271 = GM_LD(gm_b16_8, ((uint8_t *)&t270));
                        gm_th2lqbo77pvsc t272;
                        GM_ST(uint8_t, (uint8_t *)&t272 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t272 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t272 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t272), t271);
                        ((uint8_t *)&t272)[16] = 1;
                        gm_l3 = t272;
                        goto gm_lb50;
                    }
gm_lb51:;
                }
gm_lb50:;
            } else {
                gm_b16_8 t273 = gm_l15;
                gm_f_int_suffix_j594l00_sso7d0d((void *)&gm_l41, (void *)NULL, cx, NULL, t273);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                {
                    {
                        uint8_t t274 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (t274) {
                            goto gm_lb59;
                        }
                        gm_b16_8 t275 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l41) + 8));
                        gm_l18 = t275;
                        {
                            {
                                uint8_t t276 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                                if (t276) {
                                    goto gm_lb61;
                                }
                                gm_l42 = ((uint8_t)1);
                                goto gm_lb60;
                            }
gm_lb61:;
                            {
                                gm_l42 = ((uint8_t)0);
                                goto gm_lb60;
                            }
gm_lb62:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 112, 20);
                        }
gm_lb60:;
                        uint8_t t277 = gm_l42;
                        if (t277) {
                            gm_b16_8 t278 = gm_l18;
                            gm_th2lqbo77pvsc t279;
                            GM_ST(uint8_t, (uint8_t *)&t279 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&t279 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&t279 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t279), t278);
                            ((uint8_t *)&t279)[16] = 1;
                            gm_l3 = t279;
                        }
                        goto gm_lb58;
                    }
gm_lb59:;
                    {
                        uint8_t t280 = (uint8_t)!((((uint8_t *)&gm_l41))[0] != 0);
                        if (!t280) {
                            goto gm_lb63;
                        }
                        gm_tj2m9dbh1ekv6 t281 = GM_LD(gm_tj2m9dbh1ekv6, (((uint8_t *)&gm_l41) + 8));
                        gm_l19 = t281;
                        gm_tj2m9dbh1ekv6 t282 = gm_l19;
                        gm_t46lmulm8gaj3 t283;
                        GM_ST(uint8_t, (uint8_t *)&t283 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t283 + 10, 0);
                        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t283), t282);
                        ((uint8_t *)&t283)[8] = 1;
                        gm_l16 = t283;
                        goto gm_lb58;
                    }
gm_lb63:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 110, 9);
                }
gm_lb58:;
            }
        }
    }
    {
        {
            {
                uint8_t t284 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                if (!t284) {
                    goto gm_lb65;
                }
                gm_b16_8 t285 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                gm_l20 = t285;
                {
                    void * t286 = gm_l0;
                    uint64_t t287 = gm_l1;
                    void * t288 = gm_l0;
                    uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)t288) + 24));
                    gm_tl874t2atnlh3 t290 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t286, t287, t289));
                    gm_b16_8 t291 = gm_l20;
                    gm_t4gut2c9fj1kt t292;
                    gm_f_error_s6hn871_sso7d0d((void *)&t292, (void *)NULL, cx, NULL, t290, t291);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l21 = t292;
                }
                {
                    {
                        uint8_t t293 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
                        if (!t293) {
                            goto gm_lb67;
                        }
                        gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
                        gm_l22 = t294;
                        void * t295 = (void *)((uint8_t *)&F.l21);
                        gm_b16_8 t296 = gm_l22;
                        gm_tnpifv20irnph t297;
                        GM_ST(gm_b16_8, ((uint8_t *)&t297 + 0), t296);
                        gm_b16_8 t298 = gm_f_format_ooibcq2_sso7d0d((void *)NULL, cx, NULL, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&t298));
                        void * t300 = gm_l0;
                        uint64_t t301 = gm_l1;
                        uint64_t t302 = gm_l1;
                        uint64_t r303; bool o304 = __builtin_add_overflow(t302, ((uint64_t)2ULL), &r303);
                        if (o304) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 120, 81);
                        uint64_t t305 = r303;
                        gm_tl874t2atnlh3 t306 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t300, t301, t305));
                        gm_b16_8 t307 = gm_l22;
                        gm_b0_1 t308 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t295, t299, t306, t307);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb66;
                    }
gm_lb67:;
                }
gm_lb66:;
                {
                    void * t309 = gm_l0;
                    void * t310 = GM_LD(void *, (((uint8_t *)t309) + 32));
                    gm_b0_1 t311 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t310, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l21)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb64;
            }
gm_lb65:;
        }
gm_lb64:;
        uint8_t t312 = gm_l14;
        if (t312) {
            {
                void * t313 = gm_l0;
                uint32_t t314 = gm_l5;
                gm_t2lqu8jsj511d t315 = gm_l9;
                uint8_t t316 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                gm_tc70a9dbbmgkg t317 = GM_LD(gm_tc70a9dbbmgkg, ((uint8_t *)&gm_l10));
                if (t316) {
                    int64_t t318 = GM_LD(int64_t, ((uint8_t *)&gm_l11));
                    gm_l43 = t318;
                } else {
                    gm_l43 = ((int64_t)0LL);
                }
                int64_t t319 = gm_l43;
                gm_f_float_value_ip18r0p_sso7d0d((void *)&F.l23, (void *)NULL, cx, NULL, t313, t314, t315, &t317, t319);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t320 = gm_l0;
                gm_taari1s0m51a7 t321 = gm_l17;
                gm_t5sshbe29di0m t322 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l23));
                gm_ttiv0pq08sptj t323;
                GM_ST(uint16_t, (uint8_t *)&t323 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&t323 + 100, 0);
                GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t323 + 0), t322);
                GM_ST(gm_taari1s0m51a7, ((uint8_t *)&t323 + 96), t321);
                void * t324 = gm_f_new_j2spmhj_sso7d0d((void *)NULL, cx, NULL, &t323, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klutsknlgnh)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t325 = gm_l1;
                void * t326 = gm_l0;
                uint64_t t327 = GM_LD(uint64_t, (((uint8_t *)t326) + 24));
                gm_t3fcbuehh3bs2 t328;
                GM_ST(uint8_t, (uint8_t *)&t328 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t328 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t328 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t328 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t328 + 0), ((uint8_t)4ULL));
                GM_ST(void *, ((uint8_t *)&t328 + 8), t324);
                gm_b0_1 t329 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t320, &t328, t325, t327);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        } else {
            {
                void * t330 = gm_l0;
                gm_t2lqu8jsj511d t331 = gm_l9;
                uint32_t t332 = gm_l5;
                gm_f_int_value_cnmrbr4_sso7d0d((void *)&F.l24, (void *)NULL, cx, NULL, t330, t331, t332);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t333 = gm_l0;
                gm_t46lmulm8gaj3 t334 = gm_l16;
                gm_tbil905j7kv47 t335 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l24));
                gm_t4deu3b7rqgg6 t336;
                GM_ST(uint8_t, (uint8_t *)&t336 + 61, 0);
                GM_ST(uint16_t, (uint8_t *)&t336 + 62, 0);
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t336 + 0), t335);
                GM_ST(gm_t46lmulm8gaj3, ((uint8_t *)&t336 + 48), t334);
                GM_ST(uint8_t, ((uint8_t *)&t336 + 60), ((uint8_t)0));
                void * t337 = gm_f_new_q1fs5ps_sso7d0d((void *)NULL, cx, NULL, &t336, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k65opt6g4vq)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t338 = gm_l1;
                void * t339 = gm_l0;
                uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)t339) + 24));
                gm_t3fcbuehh3bs2 t341;
                GM_ST(uint8_t, (uint8_t *)&t341 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t341 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t341 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 16, 0);
                GM_ST(uint64_t, (uint8_t *)&t341 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t341 + 0), ((uint8_t)3ULL));
                GM_ST(void *, ((uint8_t *)&t341 + 8), t337);
                gm_b0_1 t342 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t333, &t341, t338, t340);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_raw_string_uf6bd4g F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* delim */
    uint8_t gm_l5; /* b */
    uint64_t gm_l6; /* run */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 1000u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l9;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    gm_l1 = t13;
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 8));
    void * t16 = gm_l0;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
    uint64_t t18 = gm_f_backtick_run_l95fb09(t15, t17);
    gm_l2 = t18;
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t21, t22, &r23);
    if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 462, 5);
    uint64_t t25 = r23;
    GM_ST(uint64_t, (((uint8_t *)t19) + 24), t25);
    void * t26 = gm_l0;
    gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)10ULL));
    ((uint8_t *)&t28)[1] = 1;
    uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
    if (t29) {
        void * t30 = gm_l0;
        void * t31 = gm_l0;
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
        if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 464, 9);
        uint64_t t35 = r33;
        GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    } else {
        {
            {
                void * t36 = gm_l0;
                gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
                gm_tqs5p4n2tq19v t38;
                GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)13ULL));
                ((uint8_t *)&t38)[1] = 1;
                uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                if (!t39) {
                    goto gm_lb2;
                }
                void * t40 = gm_l0;
                gm_tqs5p4n2tq19v t41 = gm_f_peek_at_74p8lkq(t40, ((uint64_t)1ULL));
                gm_tqs5p4n2tq19v t42;
                GM_ST(uint8_t, ((uint8_t *)&t42), ((uint8_t)10ULL));
                ((uint8_t *)&t42)[1] = 1;
                uint8_t t43 = (gm_eqb44cb3cf1n(((uint8_t *)&t41), ((uint8_t *)&t42)));
                if (!t43) {
                    goto gm_lb2;
                }
                void * t44 = gm_l0;
                void * t45 = gm_l0;
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
                uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)2ULL), &r47);
                if (o48) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 466, 9);
                uint64_t t49 = r47;
                GM_ST(uint64_t, (((uint8_t *)t44) + 24), t49);
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t50;
        gm_f_list_uvfu1k1((void *)&t50, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t50;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb3;
            }
            {
                void * t51 = gm_l0;
                gm_tqs5p4n2tq19v t52 = gm_f_peek_72bostn(t51);
                gm_l9 = t52;
                uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                if (t53) {
                    uint8_t t54 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    gm_l5 = t54;
                } else {
                    {
                        void * t55 = gm_l0;
                        uint64_t t56 = gm_l1;
                        uint64_t t57 = gm_l1;
                        uint64_t t58 = gm_l2;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 471, 41);
                        uint64_t t61 = r59;
                        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t55, t56, t61));
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_srnee0q49ttns));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(31));
                        gm_t4gut2c9fj1kt t64;
                        gm_f_error_s6hn871((void *)&t64, (void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t64;
                    }
                    void * t65 = (void *)((uint8_t *)&F.l4);
                    uint64_t t66 = gm_l2;
                    gm_t4ce0jd3tdro4 t67;
                    GM_ST(uint64_t, ((uint8_t *)&t67 + 0), t66);
                    gm_b16_8 t68 = gm_f_format_ikusttp((void *)NULL, cx, NULL, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                    gm_b0_1 t70 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t65, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t71 = gm_l0;
                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 32));
                        gm_b0_1 t73 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t72, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
                uint8_t t74 = gm_l5;
                gm_l5 = t74;
                uint8_t t75 = gm_l5;
                uint8_t t76 = ((t75 == ((uint8_t)96ULL)));
                if (t76) {
                    void * t77 = gm_l0;
                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t77) + 8));
                    void * t79 = gm_l0;
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 24));
                    uint64_t t81 = gm_f_backtick_run_l95fb09(t78, t80);
                    gm_l6 = t81;
                    void * t82 = gm_l0;
                    void * t83 = gm_l0;
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t83) + 24));
                    uint64_t t85 = gm_l6;
                    uint64_t r86; bool o87 = __builtin_add_overflow(t84, t85, &r86);
                    if (o87) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 478, 13);
                    uint64_t t88 = r86;
                    GM_ST(uint64_t, (((uint8_t *)t82) + 24), t88);
                    uint64_t t89 = gm_l6;
                    uint64_t t90 = gm_l2;
                    uint8_t t91 = ((t89 == t90));
                    if (t91) {
                        goto gm_lb3;
                    }
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t92 = gm_l6;
                    gm_l7 = t92;
                    {
                        for (;;) {
                            uint64_t t93 = gm_l8;
                            uint64_t t94 = gm_l7;
                            uint8_t t95 = (t93 < t94);
                            if (!t95) {
                                goto gm_lb6;
                            }
                            {
                                {
                                    {
                                        void * t96 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t97 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t96, ((uint8_t)96ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 480, 13);
                                }
gm_lb9:;
                            }
gm_lb8:;
                            uint64_t t98 = gm_l8;
                            uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t99;
                        }
                    }
gm_lb6:;
                } else {
                    uint8_t t100 = gm_l5;
                    uint8_t t101 = ((t100 == ((uint8_t)13ULL)));
                    if (t101) {
                        void * t102 = gm_l0;
                        gm_tqs5p4n2tq19v t103 = gm_f_peek_at_74p8lkq(t102, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t104;
                        GM_ST(uint8_t, ((uint8_t *)&t104), ((uint8_t)10ULL));
                        ((uint8_t *)&t104)[1] = 1;
                        uint8_t t105 = (gm_eqb44cb3cf1n(((uint8_t *)&t103), ((uint8_t *)&t104)));
                        if (t105) {
                            void * t106 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t107 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t106, ((uint8_t)10ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t108 = gm_l0;
                            void * t109 = gm_l0;
                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)t109) + 24));
                            uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)2ULL), &r111);
                            if (o112) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 484, 17);
                            uint64_t t113 = r111;
                            GM_ST(uint64_t, (((uint8_t *)t108) + 24), t113);
                        } else {
                            void * t114 = gm_l0;
                            gm_b0_1 t115 = gm_f_lone_cr_ktb0jvm((void *)NULL, cx, NULL, t114);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        void * t116 = (void *)((uint8_t *)&F.l3);
                        uint8_t t117 = gm_l5;
                        gm_b0_1 t118 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t116, t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t119 = gm_l0;
                        void * t120 = gm_l0;
                        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                        if (o123) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 490, 13);
                        uint64_t t124 = r122;
                        GM_ST(uint64_t, (((uint8_t *)t119) + 24), t124);
                    }
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    {
        void * t125 = gm_l0;
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t127;
        GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)1ULL));
        gm_tibupt4dmcqai t128;
        GM_ST(uint8_t, (uint8_t *)&t128 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t128 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t128 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t128 + 16), t127);
        uint64_t t129 = gm_l1;
        void * t130 = gm_l0;
        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 24));
        gm_t3fcbuehh3bs2 t132;
        GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t132 + 8), t128);
        gm_b0_1 t133 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t125, &t132, t129, t131);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_raw_string_uf6bd4g F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* delim */
    uint8_t gm_l5; /* b */
    uint64_t gm_l6; /* run */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 1000u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l9;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    gm_l1 = t13;
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 8));
    void * t16 = gm_l0;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
    uint64_t t18 = gm_f_backtick_run_l95fb09(t15, t17);
    gm_l2 = t18;
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t21, t22, &r23);
    if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 462, 5);
    uint64_t t25 = r23;
    GM_ST(uint64_t, (((uint8_t *)t19) + 24), t25);
    void * t26 = gm_l0;
    gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)10ULL));
    ((uint8_t *)&t28)[1] = 1;
    uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
    if (t29) {
        void * t30 = gm_l0;
        void * t31 = gm_l0;
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
        if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 464, 9);
        uint64_t t35 = r33;
        GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    } else {
        {
            {
                void * t36 = gm_l0;
                gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
                gm_tqs5p4n2tq19v t38;
                GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)13ULL));
                ((uint8_t *)&t38)[1] = 1;
                uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                if (!t39) {
                    goto gm_lb2;
                }
                void * t40 = gm_l0;
                gm_tqs5p4n2tq19v t41 = gm_f_peek_at_74p8lkq(t40, ((uint64_t)1ULL));
                gm_tqs5p4n2tq19v t42;
                GM_ST(uint8_t, ((uint8_t *)&t42), ((uint8_t)10ULL));
                ((uint8_t *)&t42)[1] = 1;
                uint8_t t43 = (gm_eqb44cb3cf1n(((uint8_t *)&t41), ((uint8_t *)&t42)));
                if (!t43) {
                    goto gm_lb2;
                }
                void * t44 = gm_l0;
                void * t45 = gm_l0;
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
                uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)2ULL), &r47);
                if (o48) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 466, 9);
                uint64_t t49 = r47;
                GM_ST(uint64_t, (((uint8_t *)t44) + 24), t49);
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t50;
        gm_f_list_uvfu1k1_s3ehn79((void *)&t50, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t50;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb3;
            }
            {
                void * t51 = gm_l0;
                gm_tqs5p4n2tq19v t52 = gm_f_peek_72bostn(t51);
                gm_l9 = t52;
                uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                if (t53) {
                    uint8_t t54 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    gm_l5 = t54;
                } else {
                    {
                        void * t55 = gm_l0;
                        uint64_t t56 = gm_l1;
                        uint64_t t57 = gm_l1;
                        uint64_t t58 = gm_l2;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 471, 41);
                        uint64_t t61 = r59;
                        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t55, t56, t61));
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_srnee0q49ttns));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(31));
                        gm_t4gut2c9fj1kt t64;
                        gm_f_error_s6hn871_s3ehn79((void *)&t64, (void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t64;
                    }
                    void * t65 = (void *)((uint8_t *)&F.l4);
                    uint64_t t66 = gm_l2;
                    gm_t4ce0jd3tdro4 t67;
                    GM_ST(uint64_t, ((uint8_t *)&t67 + 0), t66);
                    gm_b16_8 t68 = gm_f_format_ikusttp_s3ehn79((void *)NULL, cx, NULL, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                    gm_b0_1 t70 = gm_f_add_note_46v502s_s3ehn79((void *)NULL, cx, NULL, t65, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t71 = gm_l0;
                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 32));
                        gm_b0_1 t73 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t72, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
                uint8_t t74 = gm_l5;
                gm_l5 = t74;
                uint8_t t75 = gm_l5;
                uint8_t t76 = ((t75 == ((uint8_t)96ULL)));
                if (t76) {
                    void * t77 = gm_l0;
                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t77) + 8));
                    void * t79 = gm_l0;
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 24));
                    uint64_t t81 = gm_f_backtick_run_l95fb09(t78, t80);
                    gm_l6 = t81;
                    void * t82 = gm_l0;
                    void * t83 = gm_l0;
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t83) + 24));
                    uint64_t t85 = gm_l6;
                    uint64_t r86; bool o87 = __builtin_add_overflow(t84, t85, &r86);
                    if (o87) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 478, 13);
                    uint64_t t88 = r86;
                    GM_ST(uint64_t, (((uint8_t *)t82) + 24), t88);
                    uint64_t t89 = gm_l6;
                    uint64_t t90 = gm_l2;
                    uint8_t t91 = ((t89 == t90));
                    if (t91) {
                        goto gm_lb3;
                    }
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t92 = gm_l6;
                    gm_l7 = t92;
                    {
                        for (;;) {
                            uint64_t t93 = gm_l8;
                            uint64_t t94 = gm_l7;
                            uint8_t t95 = (t93 < t94);
                            if (!t95) {
                                goto gm_lb6;
                            }
                            {
                                {
                                    {
                                        void * t96 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t97 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t96, ((uint8_t)96ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 480, 13);
                                }
gm_lb9:;
                            }
gm_lb8:;
                            uint64_t t98 = gm_l8;
                            uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t99;
                        }
                    }
gm_lb6:;
                } else {
                    uint8_t t100 = gm_l5;
                    uint8_t t101 = ((t100 == ((uint8_t)13ULL)));
                    if (t101) {
                        void * t102 = gm_l0;
                        gm_tqs5p4n2tq19v t103 = gm_f_peek_at_74p8lkq(t102, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t104;
                        GM_ST(uint8_t, ((uint8_t *)&t104), ((uint8_t)10ULL));
                        ((uint8_t *)&t104)[1] = 1;
                        uint8_t t105 = (gm_eqb44cb3cf1n(((uint8_t *)&t103), ((uint8_t *)&t104)));
                        if (t105) {
                            void * t106 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t107 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t106, ((uint8_t)10ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t108 = gm_l0;
                            void * t109 = gm_l0;
                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)t109) + 24));
                            uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)2ULL), &r111);
                            if (o112) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 484, 17);
                            uint64_t t113 = r111;
                            GM_ST(uint64_t, (((uint8_t *)t108) + 24), t113);
                        } else {
                            void * t114 = gm_l0;
                            gm_b0_1 t115 = gm_f_lone_cr_ktb0jvm_s3ehn79((void *)NULL, cx, NULL, t114);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        void * t116 = (void *)((uint8_t *)&F.l3);
                        uint8_t t117 = gm_l5;
                        gm_b0_1 t118 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t116, t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t119 = gm_l0;
                        void * t120 = gm_l0;
                        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                        if (o123) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 490, 13);
                        uint64_t t124 = r122;
                        GM_ST(uint64_t, (((uint8_t *)t119) + 24), t124);
                    }
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    {
        void * t125 = gm_l0;
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t127;
        GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)1ULL));
        gm_tibupt4dmcqai t128;
        GM_ST(uint8_t, (uint8_t *)&t128 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t128 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t128 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t128 + 16), t127);
        uint64_t t129 = gm_l1;
        void * t130 = gm_l0;
        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 24));
        gm_t3fcbuehh3bs2 t132;
        GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t132 + 8), t128);
        gm_b0_1 t133 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t125, &t132, t129, t131);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_raw_string_uf6bd4g F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* delim */
    uint8_t gm_l5; /* b */
    uint64_t gm_l6; /* run */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 1000u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l9;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    gm_l1 = t13;
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 8));
    void * t16 = gm_l0;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
    uint64_t t18 = gm_f_backtick_run_l95fb09(t15, t17);
    gm_l2 = t18;
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t21, t22, &r23);
    if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 462, 5);
    uint64_t t25 = r23;
    GM_ST(uint64_t, (((uint8_t *)t19) + 24), t25);
    void * t26 = gm_l0;
    gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)10ULL));
    ((uint8_t *)&t28)[1] = 1;
    uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
    if (t29) {
        void * t30 = gm_l0;
        void * t31 = gm_l0;
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
        if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 464, 9);
        uint64_t t35 = r33;
        GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    } else {
        {
            {
                void * t36 = gm_l0;
                gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
                gm_tqs5p4n2tq19v t38;
                GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)13ULL));
                ((uint8_t *)&t38)[1] = 1;
                uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                if (!t39) {
                    goto gm_lb2;
                }
                void * t40 = gm_l0;
                gm_tqs5p4n2tq19v t41 = gm_f_peek_at_74p8lkq(t40, ((uint64_t)1ULL));
                gm_tqs5p4n2tq19v t42;
                GM_ST(uint8_t, ((uint8_t *)&t42), ((uint8_t)10ULL));
                ((uint8_t *)&t42)[1] = 1;
                uint8_t t43 = (gm_eqb44cb3cf1n(((uint8_t *)&t41), ((uint8_t *)&t42)));
                if (!t43) {
                    goto gm_lb2;
                }
                void * t44 = gm_l0;
                void * t45 = gm_l0;
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
                uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)2ULL), &r47);
                if (o48) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 466, 9);
                uint64_t t49 = r47;
                GM_ST(uint64_t, (((uint8_t *)t44) + 24), t49);
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t50;
        gm_f_list_uvfu1k1_s8bq5vr((void *)&t50, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t50;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb3;
            }
            {
                void * t51 = gm_l0;
                gm_tqs5p4n2tq19v t52 = gm_f_peek_72bostn(t51);
                gm_l9 = t52;
                uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                if (t53) {
                    uint8_t t54 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    gm_l5 = t54;
                } else {
                    {
                        void * t55 = gm_l0;
                        uint64_t t56 = gm_l1;
                        uint64_t t57 = gm_l1;
                        uint64_t t58 = gm_l2;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 471, 41);
                        uint64_t t61 = r59;
                        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t55, t56, t61));
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_srnee0q49ttns));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(31));
                        gm_t4gut2c9fj1kt t64;
                        gm_f_error_s6hn871_s8bq5vr((void *)&t64, (void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t64;
                    }
                    void * t65 = (void *)((uint8_t *)&F.l4);
                    uint64_t t66 = gm_l2;
                    gm_t4ce0jd3tdro4 t67;
                    GM_ST(uint64_t, ((uint8_t *)&t67 + 0), t66);
                    gm_b16_8 t68 = gm_f_format_ikusttp_s8bq5vr((void *)NULL, cx, NULL, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                    gm_b0_1 t70 = gm_f_add_note_46v502s_s8bq5vr((void *)NULL, cx, NULL, t65, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t71 = gm_l0;
                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 32));
                        gm_b0_1 t73 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t72, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
                uint8_t t74 = gm_l5;
                gm_l5 = t74;
                uint8_t t75 = gm_l5;
                uint8_t t76 = ((t75 == ((uint8_t)96ULL)));
                if (t76) {
                    void * t77 = gm_l0;
                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t77) + 8));
                    void * t79 = gm_l0;
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 24));
                    uint64_t t81 = gm_f_backtick_run_l95fb09(t78, t80);
                    gm_l6 = t81;
                    void * t82 = gm_l0;
                    void * t83 = gm_l0;
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t83) + 24));
                    uint64_t t85 = gm_l6;
                    uint64_t r86; bool o87 = __builtin_add_overflow(t84, t85, &r86);
                    if (o87) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 478, 13);
                    uint64_t t88 = r86;
                    GM_ST(uint64_t, (((uint8_t *)t82) + 24), t88);
                    uint64_t t89 = gm_l6;
                    uint64_t t90 = gm_l2;
                    uint8_t t91 = ((t89 == t90));
                    if (t91) {
                        goto gm_lb3;
                    }
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t92 = gm_l6;
                    gm_l7 = t92;
                    {
                        for (;;) {
                            uint64_t t93 = gm_l8;
                            uint64_t t94 = gm_l7;
                            uint8_t t95 = (t93 < t94);
                            if (!t95) {
                                goto gm_lb6;
                            }
                            {
                                {
                                    {
                                        void * t96 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t97 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t96, ((uint8_t)96ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 480, 13);
                                }
gm_lb9:;
                            }
gm_lb8:;
                            uint64_t t98 = gm_l8;
                            uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t99;
                        }
                    }
gm_lb6:;
                } else {
                    uint8_t t100 = gm_l5;
                    uint8_t t101 = ((t100 == ((uint8_t)13ULL)));
                    if (t101) {
                        void * t102 = gm_l0;
                        gm_tqs5p4n2tq19v t103 = gm_f_peek_at_74p8lkq(t102, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t104;
                        GM_ST(uint8_t, ((uint8_t *)&t104), ((uint8_t)10ULL));
                        ((uint8_t *)&t104)[1] = 1;
                        uint8_t t105 = (gm_eqb44cb3cf1n(((uint8_t *)&t103), ((uint8_t *)&t104)));
                        if (t105) {
                            void * t106 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t107 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t106, ((uint8_t)10ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t108 = gm_l0;
                            void * t109 = gm_l0;
                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)t109) + 24));
                            uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)2ULL), &r111);
                            if (o112) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 484, 17);
                            uint64_t t113 = r111;
                            GM_ST(uint64_t, (((uint8_t *)t108) + 24), t113);
                        } else {
                            void * t114 = gm_l0;
                            gm_b0_1 t115 = gm_f_lone_cr_ktb0jvm_s8bq5vr((void *)NULL, cx, NULL, t114);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        void * t116 = (void *)((uint8_t *)&F.l3);
                        uint8_t t117 = gm_l5;
                        gm_b0_1 t118 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t116, t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t119 = gm_l0;
                        void * t120 = gm_l0;
                        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                        if (o123) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 490, 13);
                        uint64_t t124 = r122;
                        GM_ST(uint64_t, (((uint8_t *)t119) + 24), t124);
                    }
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    {
        void * t125 = gm_l0;
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t127;
        GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)1ULL));
        gm_tibupt4dmcqai t128;
        GM_ST(uint8_t, (uint8_t *)&t128 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t128 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t128 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t128 + 16), t127);
        uint64_t t129 = gm_l1;
        void * t130 = gm_l0;
        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 24));
        gm_t3fcbuehh3bs2 t132;
        GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t132 + 8), t128);
        gm_b0_1 t133 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t125, &t132, t129, t131);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_raw_string_uf6bd4g_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lex_raw_string_uf6bd4g F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* delim */
    uint8_t gm_l5; /* b */
    uint64_t gm_l6; /* run */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 1000u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tqs5p4n2tq19v gm_l9;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    gm_l1 = t13;
    void * t14 = gm_l0;
    gm_b16_8 t15 = GM_LD(gm_b16_8, (((uint8_t *)t14) + 8));
    void * t16 = gm_l0;
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
    uint64_t t18 = gm_f_backtick_run_l95fb09(t15, t17);
    gm_l2 = t18;
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    uint64_t t22 = gm_l2;
    uint64_t r23; bool o24 = __builtin_add_overflow(t21, t22, &r23);
    if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 462, 5);
    uint64_t t25 = r23;
    GM_ST(uint64_t, (((uint8_t *)t19) + 24), t25);
    void * t26 = gm_l0;
    gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
    gm_tqs5p4n2tq19v t28;
    GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)10ULL));
    ((uint8_t *)&t28)[1] = 1;
    uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
    if (t29) {
        void * t30 = gm_l0;
        void * t31 = gm_l0;
        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
        if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 464, 9);
        uint64_t t35 = r33;
        GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
    } else {
        {
            {
                void * t36 = gm_l0;
                gm_tqs5p4n2tq19v t37 = gm_f_peek_72bostn(t36);
                gm_tqs5p4n2tq19v t38;
                GM_ST(uint8_t, ((uint8_t *)&t38), ((uint8_t)13ULL));
                ((uint8_t *)&t38)[1] = 1;
                uint8_t t39 = (gm_eqb44cb3cf1n(((uint8_t *)&t37), ((uint8_t *)&t38)));
                if (!t39) {
                    goto gm_lb2;
                }
                void * t40 = gm_l0;
                gm_tqs5p4n2tq19v t41 = gm_f_peek_at_74p8lkq(t40, ((uint64_t)1ULL));
                gm_tqs5p4n2tq19v t42;
                GM_ST(uint8_t, ((uint8_t *)&t42), ((uint8_t)10ULL));
                ((uint8_t *)&t42)[1] = 1;
                uint8_t t43 = (gm_eqb44cb3cf1n(((uint8_t *)&t41), ((uint8_t *)&t42)));
                if (!t43) {
                    goto gm_lb2;
                }
                void * t44 = gm_l0;
                void * t45 = gm_l0;
                uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)t45) + 24));
                uint64_t r47; bool o48 = __builtin_add_overflow(t46, ((uint64_t)2ULL), &r47);
                if (o48) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 466, 9);
                uint64_t t49 = r47;
                GM_ST(uint64_t, (((uint8_t *)t44) + 24), t49);
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        gm_trqfvmjtt4sij t50;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t50, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t50;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb3;
            }
            {
                void * t51 = gm_l0;
                gm_tqs5p4n2tq19v t52 = gm_f_peek_72bostn(t51);
                gm_l9 = t52;
                uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l9))[1] != 0);
                if (t53) {
                    uint8_t t54 = GM_LD(uint8_t, ((uint8_t *)&gm_l9));
                    gm_l5 = t54;
                } else {
                    {
                        void * t55 = gm_l0;
                        uint64_t t56 = gm_l1;
                        uint64_t t57 = gm_l1;
                        uint64_t t58 = gm_l2;
                        uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
                        if (o60) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 471, 41);
                        uint64_t t61 = r59;
                        gm_tl874t2atnlh3 t62 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t55, t56, t61));
                        gm_b16_8 t63;
                        GM_ST(void *, (uint8_t *)&t63, (void *)(gm_srnee0q49ttns));
                        GM_ST(uintptr_t, (uint8_t *)&t63 + 8, (uintptr_t)(31));
                        gm_t4gut2c9fj1kt t64;
                        gm_f_error_s6hn871_sso7d0d((void *)&t64, (void *)NULL, cx, NULL, t62, t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l4 = t64;
                    }
                    void * t65 = (void *)((uint8_t *)&F.l4);
                    uint64_t t66 = gm_l2;
                    gm_t4ce0jd3tdro4 t67;
                    GM_ST(uint64_t, ((uint8_t *)&t67 + 0), t66);
                    gm_b16_8 t68 = gm_f_format_ikusttp_sso7d0d((void *)NULL, cx, NULL, t67);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
                    gm_b0_1 t70 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t65, t69);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t71 = gm_l0;
                        void * t72 = GM_LD(void *, (((uint8_t *)t71) + 32));
                        gm_b0_1 t73 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t72, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l4)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb3;
                }
                uint8_t t74 = gm_l5;
                gm_l5 = t74;
                uint8_t t75 = gm_l5;
                uint8_t t76 = ((t75 == ((uint8_t)96ULL)));
                if (t76) {
                    void * t77 = gm_l0;
                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t77) + 8));
                    void * t79 = gm_l0;
                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)t79) + 24));
                    uint64_t t81 = gm_f_backtick_run_l95fb09(t78, t80);
                    gm_l6 = t81;
                    void * t82 = gm_l0;
                    void * t83 = gm_l0;
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)t83) + 24));
                    uint64_t t85 = gm_l6;
                    uint64_t r86; bool o87 = __builtin_add_overflow(t84, t85, &r86);
                    if (o87) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 478, 13);
                    uint64_t t88 = r86;
                    GM_ST(uint64_t, (((uint8_t *)t82) + 24), t88);
                    uint64_t t89 = gm_l6;
                    uint64_t t90 = gm_l2;
                    uint8_t t91 = ((t89 == t90));
                    if (t91) {
                        goto gm_lb3;
                    }
                    gm_l8 = ((uint64_t)0ULL);
                    uint64_t t92 = gm_l6;
                    gm_l7 = t92;
                    {
                        for (;;) {
                            uint64_t t93 = gm_l8;
                            uint64_t t94 = gm_l7;
                            uint8_t t95 = (t93 < t94);
                            if (!t95) {
                                goto gm_lb6;
                            }
                            {
                                {
                                    {
                                        void * t96 = (void *)((uint8_t *)&F.l3);
                                        gm_b0_1 t97 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t96, ((uint8_t)96ULL));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 480, 13);
                                }
gm_lb9:;
                            }
gm_lb8:;
                            uint64_t t98 = gm_l8;
                            uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
                            gm_l8 = t99;
                        }
                    }
gm_lb6:;
                } else {
                    uint8_t t100 = gm_l5;
                    uint8_t t101 = ((t100 == ((uint8_t)13ULL)));
                    if (t101) {
                        void * t102 = gm_l0;
                        gm_tqs5p4n2tq19v t103 = gm_f_peek_at_74p8lkq(t102, ((uint64_t)1ULL));
                        gm_tqs5p4n2tq19v t104;
                        GM_ST(uint8_t, ((uint8_t *)&t104), ((uint8_t)10ULL));
                        ((uint8_t *)&t104)[1] = 1;
                        uint8_t t105 = (gm_eqb44cb3cf1n(((uint8_t *)&t103), ((uint8_t *)&t104)));
                        if (t105) {
                            void * t106 = (void *)((uint8_t *)&F.l3);
                            gm_b0_1 t107 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t106, ((uint8_t)10ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t108 = gm_l0;
                            void * t109 = gm_l0;
                            uint64_t t110 = GM_LD(uint64_t, (((uint8_t *)t109) + 24));
                            uint64_t r111; bool o112 = __builtin_add_overflow(t110, ((uint64_t)2ULL), &r111);
                            if (o112) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 484, 17);
                            uint64_t t113 = r111;
                            GM_ST(uint64_t, (((uint8_t *)t108) + 24), t113);
                        } else {
                            void * t114 = gm_l0;
                            gm_b0_1 t115 = gm_f_lone_cr_ktb0jvm_sso7d0d((void *)NULL, cx, NULL, t114);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        void * t116 = (void *)((uint8_t *)&F.l3);
                        uint8_t t117 = gm_l5;
                        gm_b0_1 t118 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t116, t117);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t119 = gm_l0;
                        void * t120 = gm_l0;
                        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
                        uint64_t r122; bool o123 = __builtin_add_overflow(t121, ((uint64_t)1ULL), &r122);
                        if (o123) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 490, 13);
                        uint64_t t124 = r122;
                        GM_ST(uint64_t, (((uint8_t *)t119) + 24), t124);
                    }
                }
            }
gm_lb5:;
        }
    }
gm_lb3:;
    {
        void * t125 = gm_l0;
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t127;
        GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)1ULL));
        gm_tibupt4dmcqai t128;
        GM_ST(uint8_t, (uint8_t *)&t128 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t128 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t128 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t128 + 16), t127);
        uint64_t t129 = gm_l1;
        void * t130 = gm_l0;
        uint64_t t131 = GM_LD(uint64_t, (((uint8_t *)t130) + 24));
        gm_t3fcbuehh3bs2 t132;
        GM_ST(uint8_t, (uint8_t *)&t132 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t132 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t132 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t132 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t132 + 8), t128);
        gm_b0_1 t133 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t125, &t132, t129, t131);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_lex_string_bcdbdjm F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_t9qkh0rsooc8d gm_l2; /* kind */
    uint8_t gm_l4; /* b */
    uint32_t gm_l5; /* c */
    uint8_t gm_l6; /* x */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t11 = gm_l0;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 414, 5);
    uint64_t t16 = r14;
    GM_ST(uint64_t, (((uint8_t *)t11) + 24), t16);
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_uvfu1k1((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t17;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t18 = gm_l0;
                gm_tqs5p4n2tq19v t19 = gm_f_peek_72bostn(t18);
                gm_l7 = t19;
                uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
                if (t20) {
                    uint8_t t21 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    gm_l4 = t21;
                } else {
                    void * t22 = gm_l0;
                    uint64_t t23 = gm_l1;
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
                    gm_b16_8 t26;
                    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sjblck9bpb6r8));
                    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(27));
                    gm_b0_1 t27 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t22, t23, t25, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                if (t29) {
                    void * t30 = gm_l0;
                    void * t31 = gm_l0;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
                    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 422, 13);
                    uint64_t t35 = r33;
                    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
                    goto gm_lb1;
                }
                uint8_t t36 = gm_l4;
                uint8_t t37 = ((t36 == ((uint8_t)10ULL)));
                if (t37) {
                    void * t38 = gm_l0;
                    uint64_t t39 = gm_l1;
                    gm_b0_1 t40 = gm_f_unterminated_at_line_end_v8hbf1f((void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t41 = gm_l4;
                uint8_t t42 = ((t41 == ((uint8_t)13ULL)));
                if (t42) {
                    void * t43 = gm_l0;
                    gm_tqs5p4n2tq19v t44 = gm_f_peek_at_74p8lkq(t43, ((uint64_t)1ULL));
                    gm_tqs5p4n2tq19v t45;
                    GM_ST(uint8_t, ((uint8_t *)&t45), ((uint8_t)10ULL));
                    ((uint8_t *)&t45)[1] = 1;
                    uint8_t t46 = (gm_eqb44cb3cf1n(((uint8_t *)&t44), ((uint8_t *)&t45)));
                    if (t46) {
                        void * t47 = gm_l0;
                        uint64_t t48 = gm_l1;
                        gm_b0_1 t49 = gm_f_unterminated_at_line_end_v8hbf1f((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb1;
                    }
                    void * t50 = gm_l0;
                    gm_b0_1 t51 = gm_f_lone_cr_ktb0jvm((void *)NULL, cx, NULL, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    uint8_t t52 = gm_l4;
                    uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
                    if (t53) {
                        void * t54 = gm_l0;
                        gm_ts06tb4mldv43 t55 = gm_f_lex_escape_7pnp2v0((void *)NULL, cx, NULL, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t55;
                        {
                            {
                                uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t56) {
                                    goto gm_lb5;
                                }
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb5;
                                }
                                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l5 = t59;
                                void * t60 = (void *)((uint8_t *)&F.l3);
                                uint32_t t61 = gm_l5;
                                gm_b0_1 t62 = gm_f_push_utf8_bjq6ubs((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            {
                                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t63) {
                                    goto gm_lb6;
                                }
                                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)1ULL));
                                if (!t65) {
                                    goto gm_lb6;
                                }
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l6 = t66;
                                void * t67 = (void *)((uint8_t *)&F.l3);
                                uint8_t t68 = gm_l6;
                                gm_b0_1 t69 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t67, t68);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb6:;
                            {
                                uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (t70) {
                                    goto gm_lb7;
                                }
                                goto gm_lb4;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 436, 13);
                        }
gm_lb4:;
                    } else {
                        void * t71 = (void *)((uint8_t *)&F.l3);
                        uint8_t t72 = gm_l4;
                        gm_b0_1 t73 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t71, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t74 = gm_l0;
                        void * t75 = gm_l0;
                        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
                        uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                        if (o78) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 443, 13);
                        uint64_t t79 = r77;
                        GM_ST(uint64_t, (((uint8_t *)t74) + 24), t79);
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            gm_t9qkh0rsooc8d t80 = gm_l2;
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&t80) + 0));
            uint8_t t82 = (uint8_t)((t81 == ((uint8_t)2ULL)));
            if (!t82) {
                goto gm_lb9;
            }
            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            uint8_t t84 = 0;
            uint8_t t85 = ((uint8_t)0ULL);
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t83) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t83))) + i * 1, ((uint8_t *)&t85))) { t84 = 1; break; }
            uint8_t t86 = (uint8_t)(t84);
            if (!t86) {
                goto gm_lb9;
            }
            void * t87 = gm_l0;
            uint64_t t88 = gm_l1;
            void * t89 = gm_l0;
            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 24));
            gm_b16_8 t91;
            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sil0do0eri7f7));
            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(43));
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)2ULL));
            gm_b0_1 t93 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t87, t88, t90, t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        void * t94 = gm_l0;
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t96 = gm_l2;
        gm_tibupt4dmcqai t97;
        GM_ST(uint8_t, (uint8_t *)&t97 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t97 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t97 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 16), t96);
        uint64_t t98 = gm_l1;
        void * t99 = gm_l0;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)t99) + 24));
        gm_t3fcbuehh3bs2 t101;
        GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t101 + 8), t97);
        gm_b0_1 t102 = gm_f_emit_ekvv703((void *)NULL, cx, NULL, t94, &t101, t98, t100);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_lex_string_bcdbdjm F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_t9qkh0rsooc8d gm_l2; /* kind */
    uint8_t gm_l4; /* b */
    uint32_t gm_l5; /* c */
    uint8_t gm_l6; /* x */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t11 = gm_l0;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 414, 5);
    uint64_t t16 = r14;
    GM_ST(uint64_t, (((uint8_t *)t11) + 24), t16);
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_uvfu1k1_s3ehn79((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t17;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t18 = gm_l0;
                gm_tqs5p4n2tq19v t19 = gm_f_peek_72bostn(t18);
                gm_l7 = t19;
                uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
                if (t20) {
                    uint8_t t21 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    gm_l4 = t21;
                } else {
                    void * t22 = gm_l0;
                    uint64_t t23 = gm_l1;
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
                    gm_b16_8 t26;
                    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sjblck9bpb6r8));
                    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(27));
                    gm_b0_1 t27 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t22, t23, t25, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                if (t29) {
                    void * t30 = gm_l0;
                    void * t31 = gm_l0;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
                    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 422, 13);
                    uint64_t t35 = r33;
                    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
                    goto gm_lb1;
                }
                uint8_t t36 = gm_l4;
                uint8_t t37 = ((t36 == ((uint8_t)10ULL)));
                if (t37) {
                    void * t38 = gm_l0;
                    uint64_t t39 = gm_l1;
                    gm_b0_1 t40 = gm_f_unterminated_at_line_end_v8hbf1f_s3ehn79((void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t41 = gm_l4;
                uint8_t t42 = ((t41 == ((uint8_t)13ULL)));
                if (t42) {
                    void * t43 = gm_l0;
                    gm_tqs5p4n2tq19v t44 = gm_f_peek_at_74p8lkq(t43, ((uint64_t)1ULL));
                    gm_tqs5p4n2tq19v t45;
                    GM_ST(uint8_t, ((uint8_t *)&t45), ((uint8_t)10ULL));
                    ((uint8_t *)&t45)[1] = 1;
                    uint8_t t46 = (gm_eqb44cb3cf1n(((uint8_t *)&t44), ((uint8_t *)&t45)));
                    if (t46) {
                        void * t47 = gm_l0;
                        uint64_t t48 = gm_l1;
                        gm_b0_1 t49 = gm_f_unterminated_at_line_end_v8hbf1f_s3ehn79((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb1;
                    }
                    void * t50 = gm_l0;
                    gm_b0_1 t51 = gm_f_lone_cr_ktb0jvm_s3ehn79((void *)NULL, cx, NULL, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    uint8_t t52 = gm_l4;
                    uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
                    if (t53) {
                        void * t54 = gm_l0;
                        gm_ts06tb4mldv43 t55 = gm_f_lex_escape_7pnp2v0_s3ehn79((void *)NULL, cx, NULL, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t55;
                        {
                            {
                                uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t56) {
                                    goto gm_lb5;
                                }
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb5;
                                }
                                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l5 = t59;
                                void * t60 = (void *)((uint8_t *)&F.l3);
                                uint32_t t61 = gm_l5;
                                gm_b0_1 t62 = gm_f_push_utf8_bjq6ubs_s3ehn79((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            {
                                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t63) {
                                    goto gm_lb6;
                                }
                                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)1ULL));
                                if (!t65) {
                                    goto gm_lb6;
                                }
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l6 = t66;
                                void * t67 = (void *)((uint8_t *)&F.l3);
                                uint8_t t68 = gm_l6;
                                gm_b0_1 t69 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t67, t68);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb6:;
                            {
                                uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (t70) {
                                    goto gm_lb7;
                                }
                                goto gm_lb4;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 436, 13);
                        }
gm_lb4:;
                    } else {
                        void * t71 = (void *)((uint8_t *)&F.l3);
                        uint8_t t72 = gm_l4;
                        gm_b0_1 t73 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t71, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t74 = gm_l0;
                        void * t75 = gm_l0;
                        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
                        uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                        if (o78) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 443, 13);
                        uint64_t t79 = r77;
                        GM_ST(uint64_t, (((uint8_t *)t74) + 24), t79);
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            gm_t9qkh0rsooc8d t80 = gm_l2;
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&t80) + 0));
            uint8_t t82 = (uint8_t)((t81 == ((uint8_t)2ULL)));
            if (!t82) {
                goto gm_lb9;
            }
            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            uint8_t t84 = 0;
            uint8_t t85 = ((uint8_t)0ULL);
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t83) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t83))) + i * 1, ((uint8_t *)&t85))) { t84 = 1; break; }
            uint8_t t86 = (uint8_t)(t84);
            if (!t86) {
                goto gm_lb9;
            }
            void * t87 = gm_l0;
            uint64_t t88 = gm_l1;
            void * t89 = gm_l0;
            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 24));
            gm_b16_8 t91;
            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sil0do0eri7f7));
            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(43));
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)2ULL));
            gm_b0_1 t93 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t87, t88, t90, t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        void * t94 = gm_l0;
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t96 = gm_l2;
        gm_tibupt4dmcqai t97;
        GM_ST(uint8_t, (uint8_t *)&t97 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t97 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t97 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 16), t96);
        uint64_t t98 = gm_l1;
        void * t99 = gm_l0;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)t99) + 24));
        gm_t3fcbuehh3bs2 t101;
        GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t101 + 8), t97);
        gm_b0_1 t102 = gm_f_emit_ekvv703_s3ehn79((void *)NULL, cx, NULL, t94, &t101, t98, t100);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_lex_string_bcdbdjm F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_t9qkh0rsooc8d gm_l2; /* kind */
    uint8_t gm_l4; /* b */
    uint32_t gm_l5; /* c */
    uint8_t gm_l6; /* x */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t11 = gm_l0;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 414, 5);
    uint64_t t16 = r14;
    GM_ST(uint64_t, (((uint8_t *)t11) + 24), t16);
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_uvfu1k1_s8bq5vr((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t17;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t18 = gm_l0;
                gm_tqs5p4n2tq19v t19 = gm_f_peek_72bostn(t18);
                gm_l7 = t19;
                uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
                if (t20) {
                    uint8_t t21 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    gm_l4 = t21;
                } else {
                    void * t22 = gm_l0;
                    uint64_t t23 = gm_l1;
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
                    gm_b16_8 t26;
                    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sjblck9bpb6r8));
                    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(27));
                    gm_b0_1 t27 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t22, t23, t25, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                if (t29) {
                    void * t30 = gm_l0;
                    void * t31 = gm_l0;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
                    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 422, 13);
                    uint64_t t35 = r33;
                    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
                    goto gm_lb1;
                }
                uint8_t t36 = gm_l4;
                uint8_t t37 = ((t36 == ((uint8_t)10ULL)));
                if (t37) {
                    void * t38 = gm_l0;
                    uint64_t t39 = gm_l1;
                    gm_b0_1 t40 = gm_f_unterminated_at_line_end_v8hbf1f_s8bq5vr((void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t41 = gm_l4;
                uint8_t t42 = ((t41 == ((uint8_t)13ULL)));
                if (t42) {
                    void * t43 = gm_l0;
                    gm_tqs5p4n2tq19v t44 = gm_f_peek_at_74p8lkq(t43, ((uint64_t)1ULL));
                    gm_tqs5p4n2tq19v t45;
                    GM_ST(uint8_t, ((uint8_t *)&t45), ((uint8_t)10ULL));
                    ((uint8_t *)&t45)[1] = 1;
                    uint8_t t46 = (gm_eqb44cb3cf1n(((uint8_t *)&t44), ((uint8_t *)&t45)));
                    if (t46) {
                        void * t47 = gm_l0;
                        uint64_t t48 = gm_l1;
                        gm_b0_1 t49 = gm_f_unterminated_at_line_end_v8hbf1f_s8bq5vr((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb1;
                    }
                    void * t50 = gm_l0;
                    gm_b0_1 t51 = gm_f_lone_cr_ktb0jvm_s8bq5vr((void *)NULL, cx, NULL, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    uint8_t t52 = gm_l4;
                    uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
                    if (t53) {
                        void * t54 = gm_l0;
                        gm_ts06tb4mldv43 t55 = gm_f_lex_escape_7pnp2v0_s8bq5vr((void *)NULL, cx, NULL, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t55;
                        {
                            {
                                uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t56) {
                                    goto gm_lb5;
                                }
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb5;
                                }
                                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l5 = t59;
                                void * t60 = (void *)((uint8_t *)&F.l3);
                                uint32_t t61 = gm_l5;
                                gm_b0_1 t62 = gm_f_push_utf8_bjq6ubs_s8bq5vr((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            {
                                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t63) {
                                    goto gm_lb6;
                                }
                                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)1ULL));
                                if (!t65) {
                                    goto gm_lb6;
                                }
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l6 = t66;
                                void * t67 = (void *)((uint8_t *)&F.l3);
                                uint8_t t68 = gm_l6;
                                gm_b0_1 t69 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t67, t68);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb6:;
                            {
                                uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (t70) {
                                    goto gm_lb7;
                                }
                                goto gm_lb4;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 436, 13);
                        }
gm_lb4:;
                    } else {
                        void * t71 = (void *)((uint8_t *)&F.l3);
                        uint8_t t72 = gm_l4;
                        gm_b0_1 t73 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t71, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t74 = gm_l0;
                        void * t75 = gm_l0;
                        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
                        uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                        if (o78) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 443, 13);
                        uint64_t t79 = r77;
                        GM_ST(uint64_t, (((uint8_t *)t74) + 24), t79);
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            gm_t9qkh0rsooc8d t80 = gm_l2;
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&t80) + 0));
            uint8_t t82 = (uint8_t)((t81 == ((uint8_t)2ULL)));
            if (!t82) {
                goto gm_lb9;
            }
            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            uint8_t t84 = 0;
            uint8_t t85 = ((uint8_t)0ULL);
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t83) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t83))) + i * 1, ((uint8_t *)&t85))) { t84 = 1; break; }
            uint8_t t86 = (uint8_t)(t84);
            if (!t86) {
                goto gm_lb9;
            }
            void * t87 = gm_l0;
            uint64_t t88 = gm_l1;
            void * t89 = gm_l0;
            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 24));
            gm_b16_8 t91;
            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sil0do0eri7f7));
            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(43));
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)2ULL));
            gm_b0_1 t93 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t87, t88, t90, t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        void * t94 = gm_l0;
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t96 = gm_l2;
        gm_tibupt4dmcqai t97;
        GM_ST(uint8_t, (uint8_t *)&t97 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t97 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t97 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 16), t96);
        uint64_t t98 = gm_l1;
        void * t99 = gm_l0;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)t99) + 24));
        gm_t3fcbuehh3bs2 t101;
        GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t101 + 8), t97);
        gm_b0_1 t102 = gm_f_emit_ekvv703_s8bq5vr((void *)NULL, cx, NULL, t94, &t101, t98, t100);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_lex_string_bcdbdjm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_t9qkh0rsooc8d a2) {
    struct gm_fr_lex_string_bcdbdjm F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    gm_t9qkh0rsooc8d gm_l2; /* kind */
    uint8_t gm_l4; /* b */
    uint32_t gm_l5; /* c */
    uint8_t gm_l6; /* x */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l7;
    gm_ts06tb4mldv43 gm_l8;
    void * t11 = gm_l0;
    void * t12 = gm_l0;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 24));
    uint64_t r14; bool o15 = __builtin_add_overflow(t13, ((uint64_t)1ULL), &r14);
    if (o15) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 414, 5);
    uint64_t t16 = r14;
    GM_ST(uint64_t, (((uint8_t *)t11) + 24), t16);
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t17;
    }
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t18 = gm_l0;
                gm_tqs5p4n2tq19v t19 = gm_f_peek_72bostn(t18);
                gm_l7 = t19;
                uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l7))[1] != 0);
                if (t20) {
                    uint8_t t21 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    gm_l4 = t21;
                } else {
                    void * t22 = gm_l0;
                    uint64_t t23 = gm_l1;
                    void * t24 = gm_l0;
                    uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 24));
                    gm_b16_8 t26;
                    GM_ST(void *, (uint8_t *)&t26, (void *)(gm_sjblck9bpb6r8));
                    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(27));
                    gm_b0_1 t27 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t22, t23, t25, t26);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t28 = gm_l4;
                uint8_t t29 = ((t28 == ((uint8_t)34ULL)));
                if (t29) {
                    void * t30 = gm_l0;
                    void * t31 = gm_l0;
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
                    uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                    if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 422, 13);
                    uint64_t t35 = r33;
                    GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
                    goto gm_lb1;
                }
                uint8_t t36 = gm_l4;
                uint8_t t37 = ((t36 == ((uint8_t)10ULL)));
                if (t37) {
                    void * t38 = gm_l0;
                    uint64_t t39 = gm_l1;
                    gm_b0_1 t40 = gm_f_unterminated_at_line_end_v8hbf1f_sso7d0d((void *)NULL, cx, NULL, t38, t39);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
                uint8_t t41 = gm_l4;
                uint8_t t42 = ((t41 == ((uint8_t)13ULL)));
                if (t42) {
                    void * t43 = gm_l0;
                    gm_tqs5p4n2tq19v t44 = gm_f_peek_at_74p8lkq(t43, ((uint64_t)1ULL));
                    gm_tqs5p4n2tq19v t45;
                    GM_ST(uint8_t, ((uint8_t *)&t45), ((uint8_t)10ULL));
                    ((uint8_t *)&t45)[1] = 1;
                    uint8_t t46 = (gm_eqb44cb3cf1n(((uint8_t *)&t44), ((uint8_t *)&t45)));
                    if (t46) {
                        void * t47 = gm_l0;
                        uint64_t t48 = gm_l1;
                        gm_b0_1 t49 = gm_f_unterminated_at_line_end_v8hbf1f_sso7d0d((void *)NULL, cx, NULL, t47, t48);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb1;
                    }
                    void * t50 = gm_l0;
                    gm_b0_1 t51 = gm_f_lone_cr_ktb0jvm_sso7d0d((void *)NULL, cx, NULL, t50);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    uint8_t t52 = gm_l4;
                    uint8_t t53 = ((t52 == ((uint8_t)92ULL)));
                    if (t53) {
                        void * t54 = gm_l0;
                        gm_ts06tb4mldv43 t55 = gm_f_lex_escape_7pnp2v0_sso7d0d((void *)NULL, cx, NULL, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l8 = t55;
                        {
                            {
                                uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t56) {
                                    goto gm_lb5;
                                }
                                uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                                if (!t58) {
                                    goto gm_lb5;
                                }
                                uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l5 = t59;
                                void * t60 = (void *)((uint8_t *)&F.l3);
                                uint32_t t61 = gm_l5;
                                gm_b0_1 t62 = gm_f_push_utf8_bjq6ubs_sso7d0d((void *)NULL, cx, NULL, t60, t61);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb5:;
                            {
                                uint8_t t63 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (!t63) {
                                    goto gm_lb6;
                                }
                                uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
                                uint8_t t65 = (uint8_t)(t64 == ((uint8_t)1ULL));
                                if (!t65) {
                                    goto gm_lb6;
                                }
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 4));
                                gm_l6 = t66;
                                void * t67 = (void *)((uint8_t *)&F.l3);
                                uint8_t t68 = gm_l6;
                                gm_b0_1 t69 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t67, t68);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb4;
                            }
gm_lb6:;
                            {
                                uint8_t t70 = (uint8_t)((((uint8_t *)&gm_l8))[8] != 0);
                                if (t70) {
                                    goto gm_lb7;
                                }
                                goto gm_lb4;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 436, 13);
                        }
gm_lb4:;
                    } else {
                        void * t71 = (void *)((uint8_t *)&F.l3);
                        uint8_t t72 = gm_l4;
                        gm_b0_1 t73 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t71, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t74 = gm_l0;
                        void * t75 = gm_l0;
                        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)t75) + 24));
                        uint64_t r77; bool o78 = __builtin_add_overflow(t76, ((uint64_t)1ULL), &r77);
                        if (o78) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 443, 13);
                        uint64_t t79 = r77;
                        GM_ST(uint64_t, (((uint8_t *)t74) + 24), t79);
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            gm_t9qkh0rsooc8d t80 = gm_l2;
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&t80) + 0));
            uint8_t t82 = (uint8_t)((t81 == ((uint8_t)2ULL)));
            if (!t82) {
                goto gm_lb9;
            }
            gm_b16_8 t83 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            uint8_t t84 = 0;
            uint8_t t85 = ((uint8_t)0ULL);
            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t83) + 8)); i++) if (gm_eqjmccqdb90f(((uint8_t *)GM_LD(void *, ((uint8_t *)&t83))) + i * 1, ((uint8_t *)&t85))) { t84 = 1; break; }
            uint8_t t86 = (uint8_t)(t84);
            if (!t86) {
                goto gm_lb9;
            }
            void * t87 = gm_l0;
            uint64_t t88 = gm_l1;
            void * t89 = gm_l0;
            uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)t89) + 24));
            gm_b16_8 t91;
            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_sil0do0eri7f7));
            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(43));
            gm_t9qkh0rsooc8d t92;
            GM_ST(uint8_t, ((uint8_t *)&t92 + 0), ((uint8_t)2ULL));
            gm_b0_1 t93 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t87, t88, t90, t91);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb8;
        }
gm_lb9:;
    }
gm_lb8:;
    {
        void * t94 = gm_l0;
        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        gm_t9qkh0rsooc8d t96 = gm_l2;
        gm_tibupt4dmcqai t97;
        GM_ST(uint8_t, (uint8_t *)&t97 + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&t97 + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&t97 + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t97 + 0), t95);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t97 + 16), t96);
        uint64_t t98 = gm_l1;
        void * t99 = gm_l0;
        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)t99) + 24));
        gm_t3fcbuehh3bs2 t101;
        GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)5ULL));
        GM_ST(gm_tibupt4dmcqai, ((uint8_t *)&t101 + 8), t97);
        gm_b0_1 t102 = gm_f_emit_ekvv703_sso7d0d((void *)NULL, cx, NULL, t94, &t101, t98, t100);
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
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_unicode_escape_ns81oou F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* digits */
    uint32_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    uint32_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* why */
    GM_STACK_CHECK(&F, 929u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_72bostn(t10);
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)123ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (!gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        uint64_t t15 = gm_l1;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sh6hkhojsmti9));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(47));
        gm_b0_1 t19 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t14, t15, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    void * t21 = gm_l0;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 24));
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 367, 5);
    uint64_t t26 = r24;
    GM_ST(uint64_t, (((uint8_t *)t21) + 24), t26);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)t27) + 24));
    gm_l2 = t28;
    {
        for (;;) {
            void * t29 = gm_l0;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 24));
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t31) + 8) + 8));
            uint8_t t33 = (t30 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            void * t34 = gm_l0;
            void * t35 = GM_LD(void *, (((uint8_t *)t34) + 8));
            uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
            if ((uintptr_t)t38 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t38, t36, gm_srct4c97p4hek1p, 369, 54);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)t38 * 1));
            uint8_t t40 = gm_f_is_hex_digit_9lads51(t39);
            if (!t40) {
                goto gm_lb1;
            }
            {
                void * t41 = gm_l0;
                void * t42 = gm_l0;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 24));
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 369, 72);
                uint64_t t46 = r44;
                GM_ST(uint64_t, (((uint8_t *)t41) + 24), t46);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 8) + 8));
    uint64_t t50 = gm_l2;
    void * t51 = gm_l0;
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
    uint64_t t53 = (uintptr_t)t50;
    uint64_t t54 = (uintptr_t)t52;
    if (t53 > t54 || t54 > (uintptr_t)t49) gm_trap_slice(t53, t54, t49, gm_srct4c97p4hek1p, 370, 15);
    uint64_t t55 = ((uintptr_t)t52) - (uintptr_t)t50;
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(((uint8_t *)t48 + (uintptr_t)t50 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(t55));
    gm_l3 = t56;
    void * t57 = gm_l0;
    gm_tqs5p4n2tq19v t58 = gm_f_peek_72bostn(t57);
    gm_tqs5p4n2tq19v t59;
    GM_ST(uint8_t, ((uint8_t *)&t59), ((uint8_t)125ULL));
    ((uint8_t *)&t59)[1] = 1;
    uint8_t t60 = (!gm_eqb44cb3cf1n(((uint8_t *)&t58), ((uint8_t *)&t59)));
    if (t60) {
        void * t61 = gm_l0;
        uint64_t t62 = gm_l1;
        void * t63 = gm_l0;
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t63) + 24));
        gm_b16_8 t65;
        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s4hf5j4eu72mv));
        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(65));
        gm_b0_1 t66 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t61, t62, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t67;
        memset(&t67, 0, sizeof t67);
        F.ret = t67;
        goto gm_fret;
    }
    void * t68 = gm_l0;
    void * t69 = gm_l0;
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
    uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
    if (o72) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 375, 5);
    uint64_t t73 = r71;
    GM_ST(uint64_t, (((uint8_t *)t68) + 24), t73);
    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t75 = ((t74 == ((uint64_t)0ULL)));
    if (t75) {
        gm_l10 = ((uint8_t)1);
    } else {
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t77 = (t76 > ((uint64_t)6ULL));
        gm_l10 = t77;
    }
    uint8_t t78 = gm_l10;
    if (t78) {
        void * t79 = gm_l0;
        uint64_t t80 = gm_l1;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sajhc6og5bv8v));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(58));
        gm_b0_1 t84 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t79, t80, t82, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t85;
        memset(&t85, 0, sizeof t85);
        F.ret = t85;
        goto gm_fret;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t86 = gm_l3;
    gm_l5 = t86;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t87 = gm_l6;
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t89 = (t87 < t88);
            if (!t89) {
                goto gm_lb4;
            }
            {
                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t92 = gm_l6;
                {
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t90) + (uintptr_t)t92 * 1));
                        gm_l7 = t93;
                        uint32_t t94 = gm_l4;
                        uint32_t r95; bool o96 = __builtin_mul_overflow(t94, ((uint32_t)16ULL), &r95);
                        if (o96) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t97 = r95;
                        uint8_t t98 = gm_l7;
                        uint32_t t99 = gm_f_digit_value_8ogbrqp(t98);
                        uint32_t r100; bool o101 = __builtin_add_overflow(t97, t99, &r100);
                        if (o101) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t102 = r100;
                        gm_l4 = t102;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 381, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t103 = gm_l6;
            uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t104;
        }
    }
gm_lb4:;
    uint32_t t105 = gm_l4;
    uint8_t t106 = (t105 > ((uint32_t)1114111ULL));
    if (t106) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint32_t t107 = gm_l4;
        gm_l8 = t107;
        uint32_t t108 = gm_l8;
        uint8_t t109 = (((uint32_t)55296ULL) <= t108);
        if (t109) {
            uint32_t t110 = gm_l8;
            uint8_t t111 = (t110 <= ((uint32_t)57343ULL));
            gm_l12 = t111;
        } else {
            gm_l12 = ((uint8_t)0);
        }
        uint8_t t112 = gm_l12;
        gm_l11 = t112;
    }
    uint8_t t113 = gm_l11;
    if (t113) {
        uint32_t t114 = gm_l4;
        uint8_t t115 = (t114 > ((uint32_t)1114111ULL));
        if (t115) {
            gm_b16_8 t116;
            GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sovc43d45he5a));
            GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(20));
            gm_l9 = t116;
        } else {
            gm_b16_8 t117;
            GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s32vm0u5vgiu5));
            GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(17));
            gm_l9 = t117;
        }
        void * t118 = gm_l0;
        uint64_t t119 = gm_l1;
        void * t120 = gm_l0;
        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
        gm_b16_8 t122 = gm_l3;
        gm_b16_8 t123 = gm_l9;
        gm_t6j6smj7qoctu t124;
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t122);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t123);
        gm_b16_8 t125 = gm_f_format_ek7crui((void *)NULL, cx, NULL, &t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
        gm_b0_1 t127 = gm_f_error_p5r0d56((void *)NULL, cx, NULL, t118, t119, t121, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t128;
        memset(&t128, 0, sizeof t128);
        F.ret = t128;
        goto gm_fret;
    }
    uint32_t t129 = gm_l4;
    gm_tum2strs1ckr2 t130;
    GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t130 + 4), t129);
    gm_ts06tb4mldv43 t131;
    GM_ST(uint8_t, (uint8_t *)&t131 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t131 + 10, 0);
    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t131), t130);
    ((uint8_t *)&t131)[8] = 1;
    F.ret = t131;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_unicode_escape_ns81oou F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* digits */
    uint32_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    uint32_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* why */
    GM_STACK_CHECK(&F, 929u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_72bostn(t10);
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)123ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (!gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        uint64_t t15 = gm_l1;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sh6hkhojsmti9));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(47));
        gm_b0_1 t19 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t14, t15, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    void * t21 = gm_l0;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 24));
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 367, 5);
    uint64_t t26 = r24;
    GM_ST(uint64_t, (((uint8_t *)t21) + 24), t26);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)t27) + 24));
    gm_l2 = t28;
    {
        for (;;) {
            void * t29 = gm_l0;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 24));
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t31) + 8) + 8));
            uint8_t t33 = (t30 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            void * t34 = gm_l0;
            void * t35 = GM_LD(void *, (((uint8_t *)t34) + 8));
            uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
            if ((uintptr_t)t38 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t38, t36, gm_srct4c97p4hek1p, 369, 54);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)t38 * 1));
            uint8_t t40 = gm_f_is_hex_digit_9lads51(t39);
            if (!t40) {
                goto gm_lb1;
            }
            {
                void * t41 = gm_l0;
                void * t42 = gm_l0;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 24));
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 369, 72);
                uint64_t t46 = r44;
                GM_ST(uint64_t, (((uint8_t *)t41) + 24), t46);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 8) + 8));
    uint64_t t50 = gm_l2;
    void * t51 = gm_l0;
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
    uint64_t t53 = (uintptr_t)t50;
    uint64_t t54 = (uintptr_t)t52;
    if (t53 > t54 || t54 > (uintptr_t)t49) gm_trap_slice(t53, t54, t49, gm_srct4c97p4hek1p, 370, 15);
    uint64_t t55 = ((uintptr_t)t52) - (uintptr_t)t50;
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(((uint8_t *)t48 + (uintptr_t)t50 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(t55));
    gm_l3 = t56;
    void * t57 = gm_l0;
    gm_tqs5p4n2tq19v t58 = gm_f_peek_72bostn(t57);
    gm_tqs5p4n2tq19v t59;
    GM_ST(uint8_t, ((uint8_t *)&t59), ((uint8_t)125ULL));
    ((uint8_t *)&t59)[1] = 1;
    uint8_t t60 = (!gm_eqb44cb3cf1n(((uint8_t *)&t58), ((uint8_t *)&t59)));
    if (t60) {
        void * t61 = gm_l0;
        uint64_t t62 = gm_l1;
        void * t63 = gm_l0;
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t63) + 24));
        gm_b16_8 t65;
        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s4hf5j4eu72mv));
        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(65));
        gm_b0_1 t66 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t61, t62, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t67;
        memset(&t67, 0, sizeof t67);
        F.ret = t67;
        goto gm_fret;
    }
    void * t68 = gm_l0;
    void * t69 = gm_l0;
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
    uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
    if (o72) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 375, 5);
    uint64_t t73 = r71;
    GM_ST(uint64_t, (((uint8_t *)t68) + 24), t73);
    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t75 = ((t74 == ((uint64_t)0ULL)));
    if (t75) {
        gm_l10 = ((uint8_t)1);
    } else {
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t77 = (t76 > ((uint64_t)6ULL));
        gm_l10 = t77;
    }
    uint8_t t78 = gm_l10;
    if (t78) {
        void * t79 = gm_l0;
        uint64_t t80 = gm_l1;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sajhc6og5bv8v));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(58));
        gm_b0_1 t84 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t79, t80, t82, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t85;
        memset(&t85, 0, sizeof t85);
        F.ret = t85;
        goto gm_fret;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t86 = gm_l3;
    gm_l5 = t86;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t87 = gm_l6;
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t89 = (t87 < t88);
            if (!t89) {
                goto gm_lb4;
            }
            {
                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t92 = gm_l6;
                {
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t90) + (uintptr_t)t92 * 1));
                        gm_l7 = t93;
                        uint32_t t94 = gm_l4;
                        uint32_t r95; bool o96 = __builtin_mul_overflow(t94, ((uint32_t)16ULL), &r95);
                        if (o96) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t97 = r95;
                        uint8_t t98 = gm_l7;
                        uint32_t t99 = gm_f_digit_value_8ogbrqp(t98);
                        uint32_t r100; bool o101 = __builtin_add_overflow(t97, t99, &r100);
                        if (o101) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t102 = r100;
                        gm_l4 = t102;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 381, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t103 = gm_l6;
            uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t104;
        }
    }
gm_lb4:;
    uint32_t t105 = gm_l4;
    uint8_t t106 = (t105 > ((uint32_t)1114111ULL));
    if (t106) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint32_t t107 = gm_l4;
        gm_l8 = t107;
        uint32_t t108 = gm_l8;
        uint8_t t109 = (((uint32_t)55296ULL) <= t108);
        if (t109) {
            uint32_t t110 = gm_l8;
            uint8_t t111 = (t110 <= ((uint32_t)57343ULL));
            gm_l12 = t111;
        } else {
            gm_l12 = ((uint8_t)0);
        }
        uint8_t t112 = gm_l12;
        gm_l11 = t112;
    }
    uint8_t t113 = gm_l11;
    if (t113) {
        uint32_t t114 = gm_l4;
        uint8_t t115 = (t114 > ((uint32_t)1114111ULL));
        if (t115) {
            gm_b16_8 t116;
            GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sovc43d45he5a));
            GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(20));
            gm_l9 = t116;
        } else {
            gm_b16_8 t117;
            GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s32vm0u5vgiu5));
            GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(17));
            gm_l9 = t117;
        }
        void * t118 = gm_l0;
        uint64_t t119 = gm_l1;
        void * t120 = gm_l0;
        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
        gm_b16_8 t122 = gm_l3;
        gm_b16_8 t123 = gm_l9;
        gm_t6j6smj7qoctu t124;
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t122);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t123);
        gm_b16_8 t125 = gm_f_format_ek7crui_s3ehn79((void *)NULL, cx, NULL, &t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
        gm_b0_1 t127 = gm_f_error_p5r0d56_s3ehn79((void *)NULL, cx, NULL, t118, t119, t121, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t128;
        memset(&t128, 0, sizeof t128);
        F.ret = t128;
        goto gm_fret;
    }
    uint32_t t129 = gm_l4;
    gm_tum2strs1ckr2 t130;
    GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t130 + 4), t129);
    gm_ts06tb4mldv43 t131;
    GM_ST(uint8_t, (uint8_t *)&t131 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t131 + 10, 0);
    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t131), t130);
    ((uint8_t *)&t131)[8] = 1;
    F.ret = t131;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_unicode_escape_ns81oou F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* digits */
    uint32_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    uint32_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* why */
    GM_STACK_CHECK(&F, 929u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_72bostn(t10);
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)123ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (!gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        uint64_t t15 = gm_l1;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sh6hkhojsmti9));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(47));
        gm_b0_1 t19 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t14, t15, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    void * t21 = gm_l0;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 24));
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 367, 5);
    uint64_t t26 = r24;
    GM_ST(uint64_t, (((uint8_t *)t21) + 24), t26);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)t27) + 24));
    gm_l2 = t28;
    {
        for (;;) {
            void * t29 = gm_l0;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 24));
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t31) + 8) + 8));
            uint8_t t33 = (t30 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            void * t34 = gm_l0;
            void * t35 = GM_LD(void *, (((uint8_t *)t34) + 8));
            uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
            if ((uintptr_t)t38 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t38, t36, gm_srct4c97p4hek1p, 369, 54);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)t38 * 1));
            uint8_t t40 = gm_f_is_hex_digit_9lads51(t39);
            if (!t40) {
                goto gm_lb1;
            }
            {
                void * t41 = gm_l0;
                void * t42 = gm_l0;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 24));
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 369, 72);
                uint64_t t46 = r44;
                GM_ST(uint64_t, (((uint8_t *)t41) + 24), t46);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 8) + 8));
    uint64_t t50 = gm_l2;
    void * t51 = gm_l0;
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
    uint64_t t53 = (uintptr_t)t50;
    uint64_t t54 = (uintptr_t)t52;
    if (t53 > t54 || t54 > (uintptr_t)t49) gm_trap_slice(t53, t54, t49, gm_srct4c97p4hek1p, 370, 15);
    uint64_t t55 = ((uintptr_t)t52) - (uintptr_t)t50;
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(((uint8_t *)t48 + (uintptr_t)t50 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(t55));
    gm_l3 = t56;
    void * t57 = gm_l0;
    gm_tqs5p4n2tq19v t58 = gm_f_peek_72bostn(t57);
    gm_tqs5p4n2tq19v t59;
    GM_ST(uint8_t, ((uint8_t *)&t59), ((uint8_t)125ULL));
    ((uint8_t *)&t59)[1] = 1;
    uint8_t t60 = (!gm_eqb44cb3cf1n(((uint8_t *)&t58), ((uint8_t *)&t59)));
    if (t60) {
        void * t61 = gm_l0;
        uint64_t t62 = gm_l1;
        void * t63 = gm_l0;
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t63) + 24));
        gm_b16_8 t65;
        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s4hf5j4eu72mv));
        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(65));
        gm_b0_1 t66 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t61, t62, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t67;
        memset(&t67, 0, sizeof t67);
        F.ret = t67;
        goto gm_fret;
    }
    void * t68 = gm_l0;
    void * t69 = gm_l0;
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
    uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
    if (o72) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 375, 5);
    uint64_t t73 = r71;
    GM_ST(uint64_t, (((uint8_t *)t68) + 24), t73);
    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t75 = ((t74 == ((uint64_t)0ULL)));
    if (t75) {
        gm_l10 = ((uint8_t)1);
    } else {
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t77 = (t76 > ((uint64_t)6ULL));
        gm_l10 = t77;
    }
    uint8_t t78 = gm_l10;
    if (t78) {
        void * t79 = gm_l0;
        uint64_t t80 = gm_l1;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sajhc6og5bv8v));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(58));
        gm_b0_1 t84 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t79, t80, t82, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t85;
        memset(&t85, 0, sizeof t85);
        F.ret = t85;
        goto gm_fret;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t86 = gm_l3;
    gm_l5 = t86;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t87 = gm_l6;
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t89 = (t87 < t88);
            if (!t89) {
                goto gm_lb4;
            }
            {
                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t92 = gm_l6;
                {
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t90) + (uintptr_t)t92 * 1));
                        gm_l7 = t93;
                        uint32_t t94 = gm_l4;
                        uint32_t r95; bool o96 = __builtin_mul_overflow(t94, ((uint32_t)16ULL), &r95);
                        if (o96) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t97 = r95;
                        uint8_t t98 = gm_l7;
                        uint32_t t99 = gm_f_digit_value_8ogbrqp(t98);
                        uint32_t r100; bool o101 = __builtin_add_overflow(t97, t99, &r100);
                        if (o101) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t102 = r100;
                        gm_l4 = t102;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 381, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t103 = gm_l6;
            uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t104;
        }
    }
gm_lb4:;
    uint32_t t105 = gm_l4;
    uint8_t t106 = (t105 > ((uint32_t)1114111ULL));
    if (t106) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint32_t t107 = gm_l4;
        gm_l8 = t107;
        uint32_t t108 = gm_l8;
        uint8_t t109 = (((uint32_t)55296ULL) <= t108);
        if (t109) {
            uint32_t t110 = gm_l8;
            uint8_t t111 = (t110 <= ((uint32_t)57343ULL));
            gm_l12 = t111;
        } else {
            gm_l12 = ((uint8_t)0);
        }
        uint8_t t112 = gm_l12;
        gm_l11 = t112;
    }
    uint8_t t113 = gm_l11;
    if (t113) {
        uint32_t t114 = gm_l4;
        uint8_t t115 = (t114 > ((uint32_t)1114111ULL));
        if (t115) {
            gm_b16_8 t116;
            GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sovc43d45he5a));
            GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(20));
            gm_l9 = t116;
        } else {
            gm_b16_8 t117;
            GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s32vm0u5vgiu5));
            GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(17));
            gm_l9 = t117;
        }
        void * t118 = gm_l0;
        uint64_t t119 = gm_l1;
        void * t120 = gm_l0;
        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
        gm_b16_8 t122 = gm_l3;
        gm_b16_8 t123 = gm_l9;
        gm_t6j6smj7qoctu t124;
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t122);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t123);
        gm_b16_8 t125 = gm_f_format_ek7crui_s8bq5vr((void *)NULL, cx, NULL, &t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
        gm_b0_1 t127 = gm_f_error_p5r0d56_s8bq5vr((void *)NULL, cx, NULL, t118, t119, t121, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t128;
        memset(&t128, 0, sizeof t128);
        F.ret = t128;
        goto gm_fret;
    }
    uint32_t t129 = gm_l4;
    gm_tum2strs1ckr2 t130;
    GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t130 + 4), t129);
    gm_ts06tb4mldv43 t131;
    GM_ST(uint8_t, (uint8_t *)&t131 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t131 + 10, 0);
    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t131), t130);
    ((uint8_t *)&t131)[8] = 1;
    F.ret = t131;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_ts06tb4mldv43 gm_f_lex_unicode_escape_ns81oou_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_lex_unicode_escape_ns81oou F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    uint64_t gm_l2; /* start */
    gm_b16_8 gm_l3; /* digits */
    uint32_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    uint32_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* why */
    GM_STACK_CHECK(&F, 929u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    void * t10 = gm_l0;
    gm_tqs5p4n2tq19v t11 = gm_f_peek_72bostn(t10);
    gm_tqs5p4n2tq19v t12;
    GM_ST(uint8_t, ((uint8_t *)&t12), ((uint8_t)123ULL));
    ((uint8_t *)&t12)[1] = 1;
    uint8_t t13 = (!gm_eqb44cb3cf1n(((uint8_t *)&t11), ((uint8_t *)&t12)));
    if (t13) {
        void * t14 = gm_l0;
        uint64_t t15 = gm_l1;
        void * t16 = gm_l0;
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t16) + 24));
        gm_b16_8 t18;
        GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sh6hkhojsmti9));
        GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(47));
        gm_b0_1 t19 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t14, t15, t17, t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t20;
        memset(&t20, 0, sizeof t20);
        F.ret = t20;
        goto gm_fret;
    }
    void * t21 = gm_l0;
    void * t22 = gm_l0;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 24));
    uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
    if (o25) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 367, 5);
    uint64_t t26 = r24;
    GM_ST(uint64_t, (((uint8_t *)t21) + 24), t26);
    void * t27 = gm_l0;
    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)t27) + 24));
    gm_l2 = t28;
    {
        for (;;) {
            void * t29 = gm_l0;
            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 24));
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t31) + 8) + 8));
            uint8_t t33 = (t30 < t32);
            if (!t33) {
                goto gm_lb1;
            }
            void * t34 = gm_l0;
            void * t35 = GM_LD(void *, (((uint8_t *)t34) + 8));
            uint64_t t36 = GM_LD(uint64_t, ((((uint8_t *)t34) + 8) + 8));
            void * t37 = gm_l0;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 24));
            if ((uintptr_t)t38 >= (uintptr_t)(t36)) gm_trap_index((uintptr_t)t38, t36, gm_srct4c97p4hek1p, 369, 54);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t35) + (uintptr_t)t38 * 1));
            uint8_t t40 = gm_f_is_hex_digit_9lads51(t39);
            if (!t40) {
                goto gm_lb1;
            }
            {
                void * t41 = gm_l0;
                void * t42 = gm_l0;
                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t42) + 24));
                uint64_t r44; bool o45 = __builtin_add_overflow(t43, ((uint64_t)1ULL), &r44);
                if (o45) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 369, 72);
                uint64_t t46 = r44;
                GM_ST(uint64_t, (((uint8_t *)t41) + 24), t46);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t47 = gm_l0;
    void * t48 = GM_LD(void *, (((uint8_t *)t47) + 8));
    uint64_t t49 = GM_LD(uint64_t, ((((uint8_t *)t47) + 8) + 8));
    uint64_t t50 = gm_l2;
    void * t51 = gm_l0;
    uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)t51) + 24));
    uint64_t t53 = (uintptr_t)t50;
    uint64_t t54 = (uintptr_t)t52;
    if (t53 > t54 || t54 > (uintptr_t)t49) gm_trap_slice(t53, t54, t49, gm_srct4c97p4hek1p, 370, 15);
    uint64_t t55 = ((uintptr_t)t52) - (uintptr_t)t50;
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(((uint8_t *)t48 + (uintptr_t)t50 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(t55));
    gm_l3 = t56;
    void * t57 = gm_l0;
    gm_tqs5p4n2tq19v t58 = gm_f_peek_72bostn(t57);
    gm_tqs5p4n2tq19v t59;
    GM_ST(uint8_t, ((uint8_t *)&t59), ((uint8_t)125ULL));
    ((uint8_t *)&t59)[1] = 1;
    uint8_t t60 = (!gm_eqb44cb3cf1n(((uint8_t *)&t58), ((uint8_t *)&t59)));
    if (t60) {
        void * t61 = gm_l0;
        uint64_t t62 = gm_l1;
        void * t63 = gm_l0;
        uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)t63) + 24));
        gm_b16_8 t65;
        GM_ST(void *, (uint8_t *)&t65, (void *)(gm_s4hf5j4eu72mv));
        GM_ST(uintptr_t, (uint8_t *)&t65 + 8, (uintptr_t)(65));
        gm_b0_1 t66 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t61, t62, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t67;
        memset(&t67, 0, sizeof t67);
        F.ret = t67;
        goto gm_fret;
    }
    void * t68 = gm_l0;
    void * t69 = gm_l0;
    uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)t69) + 24));
    uint64_t r71; bool o72 = __builtin_add_overflow(t70, ((uint64_t)1ULL), &r71);
    if (o72) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 375, 5);
    uint64_t t73 = r71;
    GM_ST(uint64_t, (((uint8_t *)t68) + 24), t73);
    uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t75 = ((t74 == ((uint64_t)0ULL)));
    if (t75) {
        gm_l10 = ((uint8_t)1);
    } else {
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t77 = (t76 > ((uint64_t)6ULL));
        gm_l10 = t77;
    }
    uint8_t t78 = gm_l10;
    if (t78) {
        void * t79 = gm_l0;
        uint64_t t80 = gm_l1;
        void * t81 = gm_l0;
        uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)t81) + 24));
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(gm_sajhc6og5bv8v));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(58));
        gm_b0_1 t84 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t79, t80, t82, t83);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t85;
        memset(&t85, 0, sizeof t85);
        F.ret = t85;
        goto gm_fret;
    }
    gm_l4 = ((uint32_t)0ULL);
    gm_b16_8 t86 = gm_l3;
    gm_l5 = t86;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t87 = gm_l6;
            uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t89 = (t87 < t88);
            if (!t89) {
                goto gm_lb4;
            }
            {
                void * t90 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t92 = gm_l6;
                {
                    {
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)t90) + (uintptr_t)t92 * 1));
                        gm_l7 = t93;
                        uint32_t t94 = gm_l4;
                        uint32_t r95; bool o96 = __builtin_mul_overflow(t94, ((uint32_t)16ULL), &r95);
                        if (o96) gm_trap("integer overflow in `*`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t97 = r95;
                        uint8_t t98 = gm_l7;
                        uint32_t t99 = gm_f_digit_value_8ogbrqp(t98);
                        uint32_t r100; bool o101 = __builtin_add_overflow(t97, t99, &r100);
                        if (o101) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 381, 31);
                        uint32_t t102 = r100;
                        gm_l4 = t102;
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 381, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t103 = gm_l6;
            uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t104;
        }
    }
gm_lb4:;
    uint32_t t105 = gm_l4;
    uint8_t t106 = (t105 > ((uint32_t)1114111ULL));
    if (t106) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint32_t t107 = gm_l4;
        gm_l8 = t107;
        uint32_t t108 = gm_l8;
        uint8_t t109 = (((uint32_t)55296ULL) <= t108);
        if (t109) {
            uint32_t t110 = gm_l8;
            uint8_t t111 = (t110 <= ((uint32_t)57343ULL));
            gm_l12 = t111;
        } else {
            gm_l12 = ((uint8_t)0);
        }
        uint8_t t112 = gm_l12;
        gm_l11 = t112;
    }
    uint8_t t113 = gm_l11;
    if (t113) {
        uint32_t t114 = gm_l4;
        uint8_t t115 = (t114 > ((uint32_t)1114111ULL));
        if (t115) {
            gm_b16_8 t116;
            GM_ST(void *, (uint8_t *)&t116, (void *)(gm_sovc43d45he5a));
            GM_ST(uintptr_t, (uint8_t *)&t116 + 8, (uintptr_t)(20));
            gm_l9 = t116;
        } else {
            gm_b16_8 t117;
            GM_ST(void *, (uint8_t *)&t117, (void *)(gm_s32vm0u5vgiu5));
            GM_ST(uintptr_t, (uint8_t *)&t117 + 8, (uintptr_t)(17));
            gm_l9 = t117;
        }
        void * t118 = gm_l0;
        uint64_t t119 = gm_l1;
        void * t120 = gm_l0;
        uint64_t t121 = GM_LD(uint64_t, (((uint8_t *)t120) + 24));
        gm_b16_8 t122 = gm_l3;
        gm_b16_8 t123 = gm_l9;
        gm_t6j6smj7qoctu t124;
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 0), t122);
        GM_ST(gm_b16_8, ((uint8_t *)&t124 + 16), t123);
        gm_b16_8 t125 = gm_f_format_ek7crui_sso7d0d((void *)NULL, cx, NULL, &t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t126 = GM_LD(gm_b16_8, ((uint8_t *)&t125));
        gm_b0_1 t127 = gm_f_error_p5r0d56_sso7d0d((void *)NULL, cx, NULL, t118, t119, t121, t126);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_ts06tb4mldv43 t128;
        memset(&t128, 0, sizeof t128);
        F.ret = t128;
        goto gm_fret;
    }
    uint32_t t129 = gm_l4;
    gm_tum2strs1ckr2 t130;
    GM_ST(uint8_t, (uint8_t *)&t130 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t130 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t130 + 0), ((uint8_t)0ULL));
    GM_ST(uint32_t, ((uint8_t *)&t130 + 4), t129);
    gm_ts06tb4mldv43 t131;
    GM_ST(uint8_t, (uint8_t *)&t131 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t131 + 10, 0);
    GM_ST(gm_tum2strs1ckr2, ((uint8_t *)&t131), t130);
    ((uint8_t *)&t131)[8] = 1;
    F.ret = t131;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_valid_9fjef3j F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l0;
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
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t15 * 1));
                        gm_l4 = t16;
                        {
                            {
                                uint8_t t17 = gm_l4;
                                uint8_t t18 = (!(t17 == ((uint8_t)95ULL)));
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                uint8_t t19 = gm_l4;
                                uint32_t t20 = gm_f_digit_value_8ogbrqp(t19);
                                uint32_t t21 = gm_l1;
                                uint8_t t22 = (t20 >= t21);
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_f_zero_s25l990((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 219, 5);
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
    gm_b16_8 t25 = gm_l0;
    uint32_t t26 = gm_l1;
    gm_f_parse_fbta82r((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t25, t26);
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
inline __attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_valid_9fjef3j F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l0;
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
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t15 * 1));
                        gm_l4 = t16;
                        {
                            {
                                uint8_t t17 = gm_l4;
                                uint8_t t18 = (!(t17 == ((uint8_t)95ULL)));
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                uint8_t t19 = gm_l4;
                                uint32_t t20 = gm_f_digit_value_8ogbrqp(t19);
                                uint32_t t21 = gm_l1;
                                uint8_t t22 = (t20 >= t21);
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_f_zero_s25l990_s3ehn79((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 219, 5);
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
    gm_b16_8 t25 = gm_l0;
    uint32_t t26 = gm_l1;
    gm_f_parse_fbta82r_s3ehn79((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t25, t26);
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
inline __attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_valid_9fjef3j F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l0;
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
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t15 * 1));
                        gm_l4 = t16;
                        {
                            {
                                uint8_t t17 = gm_l4;
                                uint8_t t18 = (!(t17 == ((uint8_t)95ULL)));
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                uint8_t t19 = gm_l4;
                                uint32_t t20 = gm_f_digit_value_8ogbrqp(t19);
                                uint32_t t21 = gm_l1;
                                uint8_t t22 = (t20 >= t21);
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_f_zero_s25l990_s8bq5vr((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 219, 5);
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
    gm_b16_8 t25 = gm_l0;
    uint32_t t26 = gm_l1;
    gm_f_parse_fbta82r_s8bq5vr((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t25, t26);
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
inline __attribute__((aligned(4))) void gm_f_parse_valid_9fjef3j_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_valid_9fjef3j F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* radix */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint8_t gm_l4; /* c */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l0;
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
                        uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)t13) + (uintptr_t)t15 * 1));
                        gm_l4 = t16;
                        {
                            {
                                uint8_t t17 = gm_l4;
                                uint8_t t18 = (!(t17 == ((uint8_t)95ULL)));
                                if (!t18) {
                                    goto gm_lb7;
                                }
                                uint8_t t19 = gm_l4;
                                uint32_t t20 = gm_f_digit_value_8ogbrqp(t19);
                                uint32_t t21 = gm_l1;
                                uint8_t t22 = (t20 >= t21);
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                gm_f_zero_s25l990_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 219, 5);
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
    gm_b16_8 t25 = gm_l0;
    uint32_t t26 = gm_l1;
    gm_f_parse_fbta82r_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t25, t26);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_utf8_bjq6ubs F;
    void * gm_l0; /* out */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint8_t t3 = (t2 < ((uint32_t)128ULL));
    if (t3) {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint8_t t6 = (uint8_t)t5;
        gm_b0_1 t7 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t4, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t8 = gm_l1;
        uint8_t t9 = (t8 < ((uint32_t)2048ULL));
        if (t9) {
            void * t10 = gm_l0;
            uint32_t t11 = gm_l1;
            unsigned __int128 n12 = (unsigned __int128)((uint64_t)6ULL);
            if (n12 >= 32) gm_trap_shift((uint64_t)n12, "u32", gm_srct4c97p4hek1p, 395, 27);
            uint32_t t13 = (uint32_t)(t11 >> (int)n12);
            uint32_t t14 = (uint32_t)(((uint32_t)192ULL) | t13);
            uint8_t t15 = (uint8_t)t14;
            gm_b0_1 t16 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t10, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t17 = gm_l0;
            uint32_t t18 = gm_l1;
            uint32_t t19 = (uint32_t)(t18 & ((uint32_t)63ULL));
            uint32_t t20 = (uint32_t)(((uint32_t)128ULL) | t19);
            uint8_t t21 = (uint8_t)t20;
            gm_b0_1 t22 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t17, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            uint32_t t23 = gm_l1;
            uint8_t t24 = (t23 < ((uint32_t)65536ULL));
            if (t24) {
                void * t25 = gm_l0;
                uint32_t t26 = gm_l1;
                unsigned __int128 n27 = (unsigned __int128)((uint64_t)12ULL);
                if (n27 >= 32) gm_trap_shift((uint64_t)n27, "u32", gm_srct4c97p4hek1p, 398, 27);
                uint32_t t28 = (uint32_t)(t26 >> (int)n27);
                uint32_t t29 = (uint32_t)(((uint32_t)224ULL) | t28);
                uint8_t t30 = (uint8_t)t29;
                gm_b0_1 t31 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t25, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t32 = gm_l0;
                uint32_t t33 = gm_l1;
                unsigned __int128 n34 = (unsigned __int128)((uint64_t)6ULL);
                if (n34 >= 32) gm_trap_shift((uint64_t)n34, "u32", gm_srct4c97p4hek1p, 399, 28);
                uint32_t t35 = (uint32_t)(t33 >> (int)n34);
                uint32_t t36 = (uint32_t)(t35 & ((uint32_t)63ULL));
                uint32_t t37 = (uint32_t)(((uint32_t)128ULL) | t36);
                uint8_t t38 = (uint8_t)t37;
                gm_b0_1 t39 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t32, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t40 = gm_l0;
                uint32_t t41 = gm_l1;
                uint32_t t42 = (uint32_t)(t41 & ((uint32_t)63ULL));
                uint32_t t43 = (uint32_t)(((uint32_t)128ULL) | t42);
                uint8_t t44 = (uint8_t)t43;
                gm_b0_1 t45 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t40, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t46 = gm_l0;
                uint32_t t47 = gm_l1;
                unsigned __int128 n48 = (unsigned __int128)((uint64_t)18ULL);
                if (n48 >= 32) gm_trap_shift((uint64_t)n48, "u32", gm_srct4c97p4hek1p, 402, 27);
                uint32_t t49 = (uint32_t)(t47 >> (int)n48);
                uint32_t t50 = (uint32_t)(((uint32_t)240ULL) | t49);
                uint8_t t51 = (uint8_t)t50;
                gm_b0_1 t52 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t46, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t53 = gm_l0;
                uint32_t t54 = gm_l1;
                unsigned __int128 n55 = (unsigned __int128)((uint64_t)12ULL);
                if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srct4c97p4hek1p, 403, 28);
                uint32_t t56 = (uint32_t)(t54 >> (int)n55);
                uint32_t t57 = (uint32_t)(t56 & ((uint32_t)63ULL));
                uint32_t t58 = (uint32_t)(((uint32_t)128ULL) | t57);
                uint8_t t59 = (uint8_t)t58;
                gm_b0_1 t60 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t53, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t61 = gm_l0;
                uint32_t t62 = gm_l1;
                unsigned __int128 n63 = (unsigned __int128)((uint64_t)6ULL);
                if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srct4c97p4hek1p, 404, 28);
                uint32_t t64 = (uint32_t)(t62 >> (int)n63);
                uint32_t t65 = (uint32_t)(t64 & ((uint32_t)63ULL));
                uint32_t t66 = (uint32_t)(((uint32_t)128ULL) | t65);
                uint8_t t67 = (uint8_t)t66;
                gm_b0_1 t68 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t61, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t69 = gm_l0;
                uint32_t t70 = gm_l1;
                uint32_t t71 = (uint32_t)(t70 & ((uint32_t)63ULL));
                uint32_t t72 = (uint32_t)(((uint32_t)128ULL) | t71);
                uint8_t t73 = (uint8_t)t72;
                gm_b0_1 t74 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t69, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_utf8_bjq6ubs F;
    void * gm_l0; /* out */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint8_t t3 = (t2 < ((uint32_t)128ULL));
    if (t3) {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint8_t t6 = (uint8_t)t5;
        gm_b0_1 t7 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t4, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t8 = gm_l1;
        uint8_t t9 = (t8 < ((uint32_t)2048ULL));
        if (t9) {
            void * t10 = gm_l0;
            uint32_t t11 = gm_l1;
            unsigned __int128 n12 = (unsigned __int128)((uint64_t)6ULL);
            if (n12 >= 32) gm_trap_shift((uint64_t)n12, "u32", gm_srct4c97p4hek1p, 395, 27);
            uint32_t t13 = (uint32_t)(t11 >> (int)n12);
            uint32_t t14 = (uint32_t)(((uint32_t)192ULL) | t13);
            uint8_t t15 = (uint8_t)t14;
            gm_b0_1 t16 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t10, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t17 = gm_l0;
            uint32_t t18 = gm_l1;
            uint32_t t19 = (uint32_t)(t18 & ((uint32_t)63ULL));
            uint32_t t20 = (uint32_t)(((uint32_t)128ULL) | t19);
            uint8_t t21 = (uint8_t)t20;
            gm_b0_1 t22 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t17, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            uint32_t t23 = gm_l1;
            uint8_t t24 = (t23 < ((uint32_t)65536ULL));
            if (t24) {
                void * t25 = gm_l0;
                uint32_t t26 = gm_l1;
                unsigned __int128 n27 = (unsigned __int128)((uint64_t)12ULL);
                if (n27 >= 32) gm_trap_shift((uint64_t)n27, "u32", gm_srct4c97p4hek1p, 398, 27);
                uint32_t t28 = (uint32_t)(t26 >> (int)n27);
                uint32_t t29 = (uint32_t)(((uint32_t)224ULL) | t28);
                uint8_t t30 = (uint8_t)t29;
                gm_b0_1 t31 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t25, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t32 = gm_l0;
                uint32_t t33 = gm_l1;
                unsigned __int128 n34 = (unsigned __int128)((uint64_t)6ULL);
                if (n34 >= 32) gm_trap_shift((uint64_t)n34, "u32", gm_srct4c97p4hek1p, 399, 28);
                uint32_t t35 = (uint32_t)(t33 >> (int)n34);
                uint32_t t36 = (uint32_t)(t35 & ((uint32_t)63ULL));
                uint32_t t37 = (uint32_t)(((uint32_t)128ULL) | t36);
                uint8_t t38 = (uint8_t)t37;
                gm_b0_1 t39 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t32, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t40 = gm_l0;
                uint32_t t41 = gm_l1;
                uint32_t t42 = (uint32_t)(t41 & ((uint32_t)63ULL));
                uint32_t t43 = (uint32_t)(((uint32_t)128ULL) | t42);
                uint8_t t44 = (uint8_t)t43;
                gm_b0_1 t45 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t40, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t46 = gm_l0;
                uint32_t t47 = gm_l1;
                unsigned __int128 n48 = (unsigned __int128)((uint64_t)18ULL);
                if (n48 >= 32) gm_trap_shift((uint64_t)n48, "u32", gm_srct4c97p4hek1p, 402, 27);
                uint32_t t49 = (uint32_t)(t47 >> (int)n48);
                uint32_t t50 = (uint32_t)(((uint32_t)240ULL) | t49);
                uint8_t t51 = (uint8_t)t50;
                gm_b0_1 t52 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t46, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t53 = gm_l0;
                uint32_t t54 = gm_l1;
                unsigned __int128 n55 = (unsigned __int128)((uint64_t)12ULL);
                if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srct4c97p4hek1p, 403, 28);
                uint32_t t56 = (uint32_t)(t54 >> (int)n55);
                uint32_t t57 = (uint32_t)(t56 & ((uint32_t)63ULL));
                uint32_t t58 = (uint32_t)(((uint32_t)128ULL) | t57);
                uint8_t t59 = (uint8_t)t58;
                gm_b0_1 t60 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t53, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t61 = gm_l0;
                uint32_t t62 = gm_l1;
                unsigned __int128 n63 = (unsigned __int128)((uint64_t)6ULL);
                if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srct4c97p4hek1p, 404, 28);
                uint32_t t64 = (uint32_t)(t62 >> (int)n63);
                uint32_t t65 = (uint32_t)(t64 & ((uint32_t)63ULL));
                uint32_t t66 = (uint32_t)(((uint32_t)128ULL) | t65);
                uint8_t t67 = (uint8_t)t66;
                gm_b0_1 t68 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t61, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t69 = gm_l0;
                uint32_t t70 = gm_l1;
                uint32_t t71 = (uint32_t)(t70 & ((uint32_t)63ULL));
                uint32_t t72 = (uint32_t)(((uint32_t)128ULL) | t71);
                uint8_t t73 = (uint8_t)t72;
                gm_b0_1 t74 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t69, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_utf8_bjq6ubs F;
    void * gm_l0; /* out */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint8_t t3 = (t2 < ((uint32_t)128ULL));
    if (t3) {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint8_t t6 = (uint8_t)t5;
        gm_b0_1 t7 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t4, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t8 = gm_l1;
        uint8_t t9 = (t8 < ((uint32_t)2048ULL));
        if (t9) {
            void * t10 = gm_l0;
            uint32_t t11 = gm_l1;
            unsigned __int128 n12 = (unsigned __int128)((uint64_t)6ULL);
            if (n12 >= 32) gm_trap_shift((uint64_t)n12, "u32", gm_srct4c97p4hek1p, 395, 27);
            uint32_t t13 = (uint32_t)(t11 >> (int)n12);
            uint32_t t14 = (uint32_t)(((uint32_t)192ULL) | t13);
            uint8_t t15 = (uint8_t)t14;
            gm_b0_1 t16 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t10, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t17 = gm_l0;
            uint32_t t18 = gm_l1;
            uint32_t t19 = (uint32_t)(t18 & ((uint32_t)63ULL));
            uint32_t t20 = (uint32_t)(((uint32_t)128ULL) | t19);
            uint8_t t21 = (uint8_t)t20;
            gm_b0_1 t22 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t17, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            uint32_t t23 = gm_l1;
            uint8_t t24 = (t23 < ((uint32_t)65536ULL));
            if (t24) {
                void * t25 = gm_l0;
                uint32_t t26 = gm_l1;
                unsigned __int128 n27 = (unsigned __int128)((uint64_t)12ULL);
                if (n27 >= 32) gm_trap_shift((uint64_t)n27, "u32", gm_srct4c97p4hek1p, 398, 27);
                uint32_t t28 = (uint32_t)(t26 >> (int)n27);
                uint32_t t29 = (uint32_t)(((uint32_t)224ULL) | t28);
                uint8_t t30 = (uint8_t)t29;
                gm_b0_1 t31 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t25, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t32 = gm_l0;
                uint32_t t33 = gm_l1;
                unsigned __int128 n34 = (unsigned __int128)((uint64_t)6ULL);
                if (n34 >= 32) gm_trap_shift((uint64_t)n34, "u32", gm_srct4c97p4hek1p, 399, 28);
                uint32_t t35 = (uint32_t)(t33 >> (int)n34);
                uint32_t t36 = (uint32_t)(t35 & ((uint32_t)63ULL));
                uint32_t t37 = (uint32_t)(((uint32_t)128ULL) | t36);
                uint8_t t38 = (uint8_t)t37;
                gm_b0_1 t39 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t32, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t40 = gm_l0;
                uint32_t t41 = gm_l1;
                uint32_t t42 = (uint32_t)(t41 & ((uint32_t)63ULL));
                uint32_t t43 = (uint32_t)(((uint32_t)128ULL) | t42);
                uint8_t t44 = (uint8_t)t43;
                gm_b0_1 t45 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t40, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t46 = gm_l0;
                uint32_t t47 = gm_l1;
                unsigned __int128 n48 = (unsigned __int128)((uint64_t)18ULL);
                if (n48 >= 32) gm_trap_shift((uint64_t)n48, "u32", gm_srct4c97p4hek1p, 402, 27);
                uint32_t t49 = (uint32_t)(t47 >> (int)n48);
                uint32_t t50 = (uint32_t)(((uint32_t)240ULL) | t49);
                uint8_t t51 = (uint8_t)t50;
                gm_b0_1 t52 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t46, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t53 = gm_l0;
                uint32_t t54 = gm_l1;
                unsigned __int128 n55 = (unsigned __int128)((uint64_t)12ULL);
                if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srct4c97p4hek1p, 403, 28);
                uint32_t t56 = (uint32_t)(t54 >> (int)n55);
                uint32_t t57 = (uint32_t)(t56 & ((uint32_t)63ULL));
                uint32_t t58 = (uint32_t)(((uint32_t)128ULL) | t57);
                uint8_t t59 = (uint8_t)t58;
                gm_b0_1 t60 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t53, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t61 = gm_l0;
                uint32_t t62 = gm_l1;
                unsigned __int128 n63 = (unsigned __int128)((uint64_t)6ULL);
                if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srct4c97p4hek1p, 404, 28);
                uint32_t t64 = (uint32_t)(t62 >> (int)n63);
                uint32_t t65 = (uint32_t)(t64 & ((uint32_t)63ULL));
                uint32_t t66 = (uint32_t)(((uint32_t)128ULL) | t65);
                uint8_t t67 = (uint8_t)t66;
                gm_b0_1 t68 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t61, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t69 = gm_l0;
                uint32_t t70 = gm_l1;
                uint32_t t71 = (uint32_t)(t70 & ((uint32_t)63ULL));
                uint32_t t72 = (uint32_t)(((uint32_t)128ULL) | t71);
                uint8_t t73 = (uint8_t)t72;
                gm_b0_1 t74 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t69, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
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
__attribute__((aligned(4))) gm_b0_1 gm_f_push_utf8_bjq6ubs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_push_utf8_bjq6ubs F;
    void * gm_l0; /* out */
    uint32_t gm_l1; /* c */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint8_t t3 = (t2 < ((uint32_t)128ULL));
    if (t3) {
        void * t4 = gm_l0;
        uint32_t t5 = gm_l1;
        uint8_t t6 = (uint8_t)t5;
        gm_b0_1 t7 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t4, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint32_t t8 = gm_l1;
        uint8_t t9 = (t8 < ((uint32_t)2048ULL));
        if (t9) {
            void * t10 = gm_l0;
            uint32_t t11 = gm_l1;
            unsigned __int128 n12 = (unsigned __int128)((uint64_t)6ULL);
            if (n12 >= 32) gm_trap_shift((uint64_t)n12, "u32", gm_srct4c97p4hek1p, 395, 27);
            uint32_t t13 = (uint32_t)(t11 >> (int)n12);
            uint32_t t14 = (uint32_t)(((uint32_t)192ULL) | t13);
            uint8_t t15 = (uint8_t)t14;
            gm_b0_1 t16 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t10, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t17 = gm_l0;
            uint32_t t18 = gm_l1;
            uint32_t t19 = (uint32_t)(t18 & ((uint32_t)63ULL));
            uint32_t t20 = (uint32_t)(((uint32_t)128ULL) | t19);
            uint8_t t21 = (uint8_t)t20;
            gm_b0_1 t22 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t17, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            uint32_t t23 = gm_l1;
            uint8_t t24 = (t23 < ((uint32_t)65536ULL));
            if (t24) {
                void * t25 = gm_l0;
                uint32_t t26 = gm_l1;
                unsigned __int128 n27 = (unsigned __int128)((uint64_t)12ULL);
                if (n27 >= 32) gm_trap_shift((uint64_t)n27, "u32", gm_srct4c97p4hek1p, 398, 27);
                uint32_t t28 = (uint32_t)(t26 >> (int)n27);
                uint32_t t29 = (uint32_t)(((uint32_t)224ULL) | t28);
                uint8_t t30 = (uint8_t)t29;
                gm_b0_1 t31 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t25, t30);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t32 = gm_l0;
                uint32_t t33 = gm_l1;
                unsigned __int128 n34 = (unsigned __int128)((uint64_t)6ULL);
                if (n34 >= 32) gm_trap_shift((uint64_t)n34, "u32", gm_srct4c97p4hek1p, 399, 28);
                uint32_t t35 = (uint32_t)(t33 >> (int)n34);
                uint32_t t36 = (uint32_t)(t35 & ((uint32_t)63ULL));
                uint32_t t37 = (uint32_t)(((uint32_t)128ULL) | t36);
                uint8_t t38 = (uint8_t)t37;
                gm_b0_1 t39 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t32, t38);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t40 = gm_l0;
                uint32_t t41 = gm_l1;
                uint32_t t42 = (uint32_t)(t41 & ((uint32_t)63ULL));
                uint32_t t43 = (uint32_t)(((uint32_t)128ULL) | t42);
                uint8_t t44 = (uint8_t)t43;
                gm_b0_1 t45 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t40, t44);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            } else {
                void * t46 = gm_l0;
                uint32_t t47 = gm_l1;
                unsigned __int128 n48 = (unsigned __int128)((uint64_t)18ULL);
                if (n48 >= 32) gm_trap_shift((uint64_t)n48, "u32", gm_srct4c97p4hek1p, 402, 27);
                uint32_t t49 = (uint32_t)(t47 >> (int)n48);
                uint32_t t50 = (uint32_t)(((uint32_t)240ULL) | t49);
                uint8_t t51 = (uint8_t)t50;
                gm_b0_1 t52 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t46, t51);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t53 = gm_l0;
                uint32_t t54 = gm_l1;
                unsigned __int128 n55 = (unsigned __int128)((uint64_t)12ULL);
                if (n55 >= 32) gm_trap_shift((uint64_t)n55, "u32", gm_srct4c97p4hek1p, 403, 28);
                uint32_t t56 = (uint32_t)(t54 >> (int)n55);
                uint32_t t57 = (uint32_t)(t56 & ((uint32_t)63ULL));
                uint32_t t58 = (uint32_t)(((uint32_t)128ULL) | t57);
                uint8_t t59 = (uint8_t)t58;
                gm_b0_1 t60 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t53, t59);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t61 = gm_l0;
                uint32_t t62 = gm_l1;
                unsigned __int128 n63 = (unsigned __int128)((uint64_t)6ULL);
                if (n63 >= 32) gm_trap_shift((uint64_t)n63, "u32", gm_srct4c97p4hek1p, 404, 28);
                uint32_t t64 = (uint32_t)(t62 >> (int)n63);
                uint32_t t65 = (uint32_t)(t64 & ((uint32_t)63ULL));
                uint32_t t66 = (uint32_t)(((uint32_t)128ULL) | t65);
                uint8_t t67 = (uint8_t)t66;
                gm_b0_1 t68 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t61, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t69 = gm_l0;
                uint32_t t70 = gm_l1;
                uint32_t t71 = (uint32_t)(t70 & ((uint32_t)63ULL));
                uint32_t t72 = (uint32_t)(((uint32_t)128ULL) | t71);
                uint8_t t73 = (uint8_t)t72;
                gm_b0_1 t74 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t69, t73);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_radix_name_5kts8t0(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_radix_name_5kts8t0 F;
    uint32_t gm_l0; /* radix */
    GM_STACK_CHECK_SHALLOW(&F, 147u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    {
        {
            uint32_t t7 = gm_l0;
            uint8_t t8 = ((t7 == ((uint32_t)2ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            gm_b16_8 t9;
            GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s8e72gdumihb1));
            GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(6));
            gm_l1 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint32_t t10 = gm_l0;
            uint8_t t11 = ((t10 == ((uint32_t)8ULL)));
            if (!t11) {
                goto gm_lb3;
            }
            gm_b16_8 t12;
            GM_ST(void *, (uint8_t *)&t12, (void *)(gm_su30pqbigkn5m));
            GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(5));
            gm_l1 = t12;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint32_t t13 = gm_l0;
            uint8_t t14 = ((t13 == ((uint32_t)10ULL)));
            if (!t14) {
                goto gm_lb4;
            }
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sqhghq789nvm0));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(7));
            gm_l1 = t15;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_b16_8 t16;
            GM_ST(void *, (uint8_t *)&t16, (void *)(gm_safnb563bt6ue));
            GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(11));
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 496, 43);
    }
gm_lb1:;
    gm_b16_8 t17 = gm_l1;
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_scan_digits_jhpsv6j F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    void * gm_l2; /* err */
    uint64_t gm_l3; /* start */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* ok */
    gm_b16_8 gm_l6; /* text */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint8_t gm_l10; /* c */
    GM_STACK_CHECK(&F, 820u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    gm_l3 = t21;
    {
        for (;;) {
            void * t22 = gm_l0;
            gm_tqs5p4n2tq19v t23 = gm_f_peek_72bostn(t22);
            gm_l11 = t23;
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t24) {
                goto gm_lb1;
            }
            uint8_t t25 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l4 = t25;
            {
                uint32_t t26 = gm_l1;
                uint8_t t27 = ((t26 == ((uint32_t)16ULL)));
                if (t27) {
                    uint8_t t28 = gm_l4;
                    uint8_t t29 = gm_f_is_hex_digit_9lads51(t28);
                    gm_l5 = t29;
                } else {
                    uint8_t t30 = gm_l4;
                    uint8_t t31 = gm_f_is_digit_2hoggnj(t30);
                    gm_l5 = t31;
                }
                uint8_t t32 = gm_l5;
                if (t32) {
                    gm_l12 = ((uint8_t)1);
                } else {
                    uint8_t t33 = gm_l4;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    gm_l12 = t34;
                }
                uint8_t t35 = gm_l12;
                uint8_t t36 = (uint8_t)!t35;
                if (t36) {
                    goto gm_lb1;
                }
                void * t37 = gm_l0;
                void * t38 = gm_l0;
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 24));
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 160, 9);
                uint64_t t42 = r40;
                GM_ST(uint64_t, (((uint8_t *)t37) + 24), t42);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t43 = gm_l0;
    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 8));
    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 8) + 8));
    uint64_t t46 = gm_l3;
    void * t47 = gm_l0;
    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
    uint64_t t49 = (uintptr_t)t46;
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t45) gm_trap_slice(t49, t50, t45, gm_srct4c97p4hek1p, 162, 13);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)t46;
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l6 = t52;
    {
        {
            void * t53 = gm_l2;
            {
                {
                    uint8_t t54 = (uint8_t)((((uint8_t *)t53))[16] != 0);
                    if (t54) {
                        goto gm_lb7;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 163, 8);
            }
gm_lb6:;
            uint8_t t55 = gm_l13;
            if (!t55) {
                goto gm_lb5;
            }
            gm_b16_8 t56 = gm_l6;
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sfdbfrv46lihd));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
            uint8_t t58 = gm_f_starts_with_6vvt01e(t56, t57);
            if (t58) {
                gm_l15 = ((uint8_t)1);
            } else {
                gm_b16_8 t59 = gm_l6;
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sfdbfrv46lihd));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
                uint8_t t61 = gm_f_ends_with_biriu5l(t59, t60);
                gm_l15 = t61;
            }
            uint8_t t62 = gm_l15;
            if (t62) {
                gm_l14 = ((uint8_t)1);
            } else {
                gm_b16_8 t63 = gm_l6;
                gm_b16_8 t64;
                GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sebojpbfjfgaf));
                GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(2));
                uint8_t t65 = gm_f_contains_gkki4kq(t63, t64);
                gm_l14 = t65;
            }
            uint8_t t66 = gm_l14;
            if (!t66) {
                goto gm_lb5;
            }
            void * t67 = gm_l2;
            gm_b16_8 t68;
            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sg550i4fp569j));
            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(54));
            gm_th2lqbo77pvsc t69;
            GM_ST(uint8_t, (uint8_t *)&t69 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t69), t68);
            ((uint8_t *)&t69)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t67), t69);
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t70 = gm_l2;
    {
        {
            uint8_t t71 = (uint8_t)((((uint8_t *)t70))[16] != 0);
            if (t71) {
                goto gm_lb10;
            }
            gm_l16 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb10:;
        {
            gm_l16 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 166, 8);
    }
gm_lb9:;
    uint8_t t72 = gm_l16;
    if (t72) {
        gm_b16_8 t73 = gm_l6;
        gm_l7 = t73;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t74 = gm_l8;
                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t76 = (t74 < t75);
                if (!t76) {
                    goto gm_lb12;
                }
                {
                    uint64_t t77 = gm_l8;
                    void * t78 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t80 = gm_l8;
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t78) + (uintptr_t)t80 * 1));
                    gm_tf5srh4mp4b3i t82;
                    GM_ST(uint8_t, (uint8_t *)&t82 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t82 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t82 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t82 + 0), t77);
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 8), t81);
                    gm_l17 = t82;
                    {
                        {
                            uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                            gm_l9 = t83;
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 8));
                            gm_l10 = t84;
                            {
                                {
                                    uint8_t t85 = gm_l10;
                                    uint8_t t86 = (!(t85 == ((uint8_t)95ULL)));
                                    if (!t86) {
                                        goto gm_lb18;
                                    }
                                    uint8_t t87 = gm_l10;
                                    uint32_t t88 = gm_f_digit_value_8ogbrqp(t87);
                                    uint32_t t89 = gm_l1;
                                    uint8_t t90 = (t88 >= t89);
                                    if (!t90) {
                                        goto gm_lb18;
                                    }
                                    {
                                        void * t91 = gm_l2;
                                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t94 = gm_l9;
                                        uint64_t t95 = gm_l9;
                                        uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)1ULL), &r96);
                                        if (o97) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 169, 79);
                                        uint64_t t98 = r96;
                                        uint64_t t99 = (uintptr_t)t94;
                                        uint64_t t100 = (uintptr_t)t98;
                                        if (t99 > t100 || t100 > (uintptr_t)t93) gm_trap_slice(t99, t100, t93, gm_srct4c97p4hek1p, 169, 71);
                                        uint64_t t101 = ((uintptr_t)t98) - (uintptr_t)t94;
                                        gm_b16_8 t102;
                                        GM_ST(void *, (uint8_t *)&t102, (void *)(((uint8_t *)t92 + (uintptr_t)t94 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(t101));
                                        uint32_t t103 = gm_l1;
                                        gm_b16_8 t104 = gm_f_radix_name_5kts8t0(t103);
                                        gm_t6j6smj7qoctu t105;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t102);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                                        gm_b16_8 t106 = gm_f_format_51h4888((void *)NULL, cx, NULL, &t105);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                        gm_th2lqbo77pvsc t108;
                                        GM_ST(uint8_t, (uint8_t *)&t108 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t108 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t108 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t108), t107);
                                        ((uint8_t *)&t108)[16] = 1;
                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t91), t108);
                                    }
                                    goto gm_lb12;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 167, 9);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t109 = gm_l8;
                uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t110;
            }
        }
gm_lb12:;
    }
    uint64_t t111 = gm_l3;
    void * t112 = gm_l0;
    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)t112) + 24));
    gm_t2lqu8jsj511d t114;
    GM_ST(uint64_t, ((uint8_t *)&t114 + 0), t111);
    GM_ST(uint64_t, ((uint8_t *)&t114 + 8), t113);
    F.ret = t114;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_scan_digits_jhpsv6j F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    void * gm_l2; /* err */
    uint64_t gm_l3; /* start */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* ok */
    gm_b16_8 gm_l6; /* text */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint8_t gm_l10; /* c */
    GM_STACK_CHECK(&F, 820u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    gm_l3 = t21;
    {
        for (;;) {
            void * t22 = gm_l0;
            gm_tqs5p4n2tq19v t23 = gm_f_peek_72bostn(t22);
            gm_l11 = t23;
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t24) {
                goto gm_lb1;
            }
            uint8_t t25 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l4 = t25;
            {
                uint32_t t26 = gm_l1;
                uint8_t t27 = ((t26 == ((uint32_t)16ULL)));
                if (t27) {
                    uint8_t t28 = gm_l4;
                    uint8_t t29 = gm_f_is_hex_digit_9lads51(t28);
                    gm_l5 = t29;
                } else {
                    uint8_t t30 = gm_l4;
                    uint8_t t31 = gm_f_is_digit_2hoggnj(t30);
                    gm_l5 = t31;
                }
                uint8_t t32 = gm_l5;
                if (t32) {
                    gm_l12 = ((uint8_t)1);
                } else {
                    uint8_t t33 = gm_l4;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    gm_l12 = t34;
                }
                uint8_t t35 = gm_l12;
                uint8_t t36 = (uint8_t)!t35;
                if (t36) {
                    goto gm_lb1;
                }
                void * t37 = gm_l0;
                void * t38 = gm_l0;
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 24));
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 160, 9);
                uint64_t t42 = r40;
                GM_ST(uint64_t, (((uint8_t *)t37) + 24), t42);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t43 = gm_l0;
    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 8));
    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 8) + 8));
    uint64_t t46 = gm_l3;
    void * t47 = gm_l0;
    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
    uint64_t t49 = (uintptr_t)t46;
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t45) gm_trap_slice(t49, t50, t45, gm_srct4c97p4hek1p, 162, 13);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)t46;
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l6 = t52;
    {
        {
            void * t53 = gm_l2;
            {
                {
                    uint8_t t54 = (uint8_t)((((uint8_t *)t53))[16] != 0);
                    if (t54) {
                        goto gm_lb7;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 163, 8);
            }
gm_lb6:;
            uint8_t t55 = gm_l13;
            if (!t55) {
                goto gm_lb5;
            }
            gm_b16_8 t56 = gm_l6;
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sfdbfrv46lihd));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
            uint8_t t58 = gm_f_starts_with_6vvt01e(t56, t57);
            if (t58) {
                gm_l15 = ((uint8_t)1);
            } else {
                gm_b16_8 t59 = gm_l6;
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sfdbfrv46lihd));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
                uint8_t t61 = gm_f_ends_with_biriu5l(t59, t60);
                gm_l15 = t61;
            }
            uint8_t t62 = gm_l15;
            if (t62) {
                gm_l14 = ((uint8_t)1);
            } else {
                gm_b16_8 t63 = gm_l6;
                gm_b16_8 t64;
                GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sebojpbfjfgaf));
                GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(2));
                uint8_t t65 = gm_f_contains_gkki4kq(t63, t64);
                gm_l14 = t65;
            }
            uint8_t t66 = gm_l14;
            if (!t66) {
                goto gm_lb5;
            }
            void * t67 = gm_l2;
            gm_b16_8 t68;
            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sg550i4fp569j));
            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(54));
            gm_th2lqbo77pvsc t69;
            GM_ST(uint8_t, (uint8_t *)&t69 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t69), t68);
            ((uint8_t *)&t69)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t67), t69);
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t70 = gm_l2;
    {
        {
            uint8_t t71 = (uint8_t)((((uint8_t *)t70))[16] != 0);
            if (t71) {
                goto gm_lb10;
            }
            gm_l16 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb10:;
        {
            gm_l16 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 166, 8);
    }
gm_lb9:;
    uint8_t t72 = gm_l16;
    if (t72) {
        gm_b16_8 t73 = gm_l6;
        gm_l7 = t73;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t74 = gm_l8;
                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t76 = (t74 < t75);
                if (!t76) {
                    goto gm_lb12;
                }
                {
                    uint64_t t77 = gm_l8;
                    void * t78 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t80 = gm_l8;
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t78) + (uintptr_t)t80 * 1));
                    gm_tf5srh4mp4b3i t82;
                    GM_ST(uint8_t, (uint8_t *)&t82 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t82 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t82 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t82 + 0), t77);
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 8), t81);
                    gm_l17 = t82;
                    {
                        {
                            uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                            gm_l9 = t83;
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 8));
                            gm_l10 = t84;
                            {
                                {
                                    uint8_t t85 = gm_l10;
                                    uint8_t t86 = (!(t85 == ((uint8_t)95ULL)));
                                    if (!t86) {
                                        goto gm_lb18;
                                    }
                                    uint8_t t87 = gm_l10;
                                    uint32_t t88 = gm_f_digit_value_8ogbrqp(t87);
                                    uint32_t t89 = gm_l1;
                                    uint8_t t90 = (t88 >= t89);
                                    if (!t90) {
                                        goto gm_lb18;
                                    }
                                    {
                                        void * t91 = gm_l2;
                                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t94 = gm_l9;
                                        uint64_t t95 = gm_l9;
                                        uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)1ULL), &r96);
                                        if (o97) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 169, 79);
                                        uint64_t t98 = r96;
                                        uint64_t t99 = (uintptr_t)t94;
                                        uint64_t t100 = (uintptr_t)t98;
                                        if (t99 > t100 || t100 > (uintptr_t)t93) gm_trap_slice(t99, t100, t93, gm_srct4c97p4hek1p, 169, 71);
                                        uint64_t t101 = ((uintptr_t)t98) - (uintptr_t)t94;
                                        gm_b16_8 t102;
                                        GM_ST(void *, (uint8_t *)&t102, (void *)(((uint8_t *)t92 + (uintptr_t)t94 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(t101));
                                        uint32_t t103 = gm_l1;
                                        gm_b16_8 t104 = gm_f_radix_name_5kts8t0(t103);
                                        gm_t6j6smj7qoctu t105;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t102);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                                        gm_b16_8 t106 = gm_f_format_51h4888_s3ehn79((void *)NULL, cx, NULL, &t105);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                        gm_th2lqbo77pvsc t108;
                                        GM_ST(uint8_t, (uint8_t *)&t108 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t108 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t108 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t108), t107);
                                        ((uint8_t *)&t108)[16] = 1;
                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t91), t108);
                                    }
                                    goto gm_lb12;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 167, 9);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t109 = gm_l8;
                uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t110;
            }
        }
gm_lb12:;
    }
    uint64_t t111 = gm_l3;
    void * t112 = gm_l0;
    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)t112) + 24));
    gm_t2lqu8jsj511d t114;
    GM_ST(uint64_t, ((uint8_t *)&t114 + 0), t111);
    GM_ST(uint64_t, ((uint8_t *)&t114 + 8), t113);
    F.ret = t114;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_scan_digits_jhpsv6j F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    void * gm_l2; /* err */
    uint64_t gm_l3; /* start */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* ok */
    gm_b16_8 gm_l6; /* text */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint8_t gm_l10; /* c */
    GM_STACK_CHECK(&F, 820u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    gm_l3 = t21;
    {
        for (;;) {
            void * t22 = gm_l0;
            gm_tqs5p4n2tq19v t23 = gm_f_peek_72bostn(t22);
            gm_l11 = t23;
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t24) {
                goto gm_lb1;
            }
            uint8_t t25 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l4 = t25;
            {
                uint32_t t26 = gm_l1;
                uint8_t t27 = ((t26 == ((uint32_t)16ULL)));
                if (t27) {
                    uint8_t t28 = gm_l4;
                    uint8_t t29 = gm_f_is_hex_digit_9lads51(t28);
                    gm_l5 = t29;
                } else {
                    uint8_t t30 = gm_l4;
                    uint8_t t31 = gm_f_is_digit_2hoggnj(t30);
                    gm_l5 = t31;
                }
                uint8_t t32 = gm_l5;
                if (t32) {
                    gm_l12 = ((uint8_t)1);
                } else {
                    uint8_t t33 = gm_l4;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    gm_l12 = t34;
                }
                uint8_t t35 = gm_l12;
                uint8_t t36 = (uint8_t)!t35;
                if (t36) {
                    goto gm_lb1;
                }
                void * t37 = gm_l0;
                void * t38 = gm_l0;
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 24));
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 160, 9);
                uint64_t t42 = r40;
                GM_ST(uint64_t, (((uint8_t *)t37) + 24), t42);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t43 = gm_l0;
    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 8));
    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 8) + 8));
    uint64_t t46 = gm_l3;
    void * t47 = gm_l0;
    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
    uint64_t t49 = (uintptr_t)t46;
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t45) gm_trap_slice(t49, t50, t45, gm_srct4c97p4hek1p, 162, 13);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)t46;
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l6 = t52;
    {
        {
            void * t53 = gm_l2;
            {
                {
                    uint8_t t54 = (uint8_t)((((uint8_t *)t53))[16] != 0);
                    if (t54) {
                        goto gm_lb7;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 163, 8);
            }
gm_lb6:;
            uint8_t t55 = gm_l13;
            if (!t55) {
                goto gm_lb5;
            }
            gm_b16_8 t56 = gm_l6;
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sfdbfrv46lihd));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
            uint8_t t58 = gm_f_starts_with_6vvt01e(t56, t57);
            if (t58) {
                gm_l15 = ((uint8_t)1);
            } else {
                gm_b16_8 t59 = gm_l6;
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sfdbfrv46lihd));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
                uint8_t t61 = gm_f_ends_with_biriu5l(t59, t60);
                gm_l15 = t61;
            }
            uint8_t t62 = gm_l15;
            if (t62) {
                gm_l14 = ((uint8_t)1);
            } else {
                gm_b16_8 t63 = gm_l6;
                gm_b16_8 t64;
                GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sebojpbfjfgaf));
                GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(2));
                uint8_t t65 = gm_f_contains_gkki4kq(t63, t64);
                gm_l14 = t65;
            }
            uint8_t t66 = gm_l14;
            if (!t66) {
                goto gm_lb5;
            }
            void * t67 = gm_l2;
            gm_b16_8 t68;
            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sg550i4fp569j));
            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(54));
            gm_th2lqbo77pvsc t69;
            GM_ST(uint8_t, (uint8_t *)&t69 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t69), t68);
            ((uint8_t *)&t69)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t67), t69);
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t70 = gm_l2;
    {
        {
            uint8_t t71 = (uint8_t)((((uint8_t *)t70))[16] != 0);
            if (t71) {
                goto gm_lb10;
            }
            gm_l16 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb10:;
        {
            gm_l16 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 166, 8);
    }
gm_lb9:;
    uint8_t t72 = gm_l16;
    if (t72) {
        gm_b16_8 t73 = gm_l6;
        gm_l7 = t73;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t74 = gm_l8;
                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t76 = (t74 < t75);
                if (!t76) {
                    goto gm_lb12;
                }
                {
                    uint64_t t77 = gm_l8;
                    void * t78 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t80 = gm_l8;
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t78) + (uintptr_t)t80 * 1));
                    gm_tf5srh4mp4b3i t82;
                    GM_ST(uint8_t, (uint8_t *)&t82 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t82 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t82 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t82 + 0), t77);
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 8), t81);
                    gm_l17 = t82;
                    {
                        {
                            uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                            gm_l9 = t83;
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 8));
                            gm_l10 = t84;
                            {
                                {
                                    uint8_t t85 = gm_l10;
                                    uint8_t t86 = (!(t85 == ((uint8_t)95ULL)));
                                    if (!t86) {
                                        goto gm_lb18;
                                    }
                                    uint8_t t87 = gm_l10;
                                    uint32_t t88 = gm_f_digit_value_8ogbrqp(t87);
                                    uint32_t t89 = gm_l1;
                                    uint8_t t90 = (t88 >= t89);
                                    if (!t90) {
                                        goto gm_lb18;
                                    }
                                    {
                                        void * t91 = gm_l2;
                                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t94 = gm_l9;
                                        uint64_t t95 = gm_l9;
                                        uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)1ULL), &r96);
                                        if (o97) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 169, 79);
                                        uint64_t t98 = r96;
                                        uint64_t t99 = (uintptr_t)t94;
                                        uint64_t t100 = (uintptr_t)t98;
                                        if (t99 > t100 || t100 > (uintptr_t)t93) gm_trap_slice(t99, t100, t93, gm_srct4c97p4hek1p, 169, 71);
                                        uint64_t t101 = ((uintptr_t)t98) - (uintptr_t)t94;
                                        gm_b16_8 t102;
                                        GM_ST(void *, (uint8_t *)&t102, (void *)(((uint8_t *)t92 + (uintptr_t)t94 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(t101));
                                        uint32_t t103 = gm_l1;
                                        gm_b16_8 t104 = gm_f_radix_name_5kts8t0(t103);
                                        gm_t6j6smj7qoctu t105;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t102);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                                        gm_b16_8 t106 = gm_f_format_51h4888_s8bq5vr((void *)NULL, cx, NULL, &t105);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                        gm_th2lqbo77pvsc t108;
                                        GM_ST(uint8_t, (uint8_t *)&t108 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t108 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t108 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t108), t107);
                                        ((uint8_t *)&t108)[16] = 1;
                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t91), t108);
                                    }
                                    goto gm_lb12;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 167, 9);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t109 = gm_l8;
                uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t110;
            }
        }
gm_lb12:;
    }
    uint64_t t111 = gm_l3;
    void * t112 = gm_l0;
    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)t112) + 24));
    gm_t2lqu8jsj511d t114;
    GM_ST(uint64_t, ((uint8_t *)&t114 + 0), t111);
    GM_ST(uint64_t, ((uint8_t *)&t114 + 8), t113);
    F.ret = t114;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_scan_digits_jhpsv6j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_scan_digits_jhpsv6j F;
    void * gm_l0; /* lx */
    uint32_t gm_l1; /* radix */
    void * gm_l2; /* err */
    uint64_t gm_l3; /* start */
    uint8_t gm_l4; /* c */
    uint8_t gm_l5; /* ok */
    gm_b16_8 gm_l6; /* text */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint8_t gm_l10; /* c */
    GM_STACK_CHECK(&F, 820u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tqs5p4n2tq19v gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    uint8_t gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    void * t20 = gm_l0;
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t20) + 24));
    gm_l3 = t21;
    {
        for (;;) {
            void * t22 = gm_l0;
            gm_tqs5p4n2tq19v t23 = gm_f_peek_72bostn(t22);
            gm_l11 = t23;
            uint8_t t24 = (uint8_t)((((uint8_t *)&gm_l11))[1] != 0);
            if (!t24) {
                goto gm_lb1;
            }
            uint8_t t25 = GM_LD(uint8_t, ((uint8_t *)&gm_l11));
            gm_l4 = t25;
            {
                uint32_t t26 = gm_l1;
                uint8_t t27 = ((t26 == ((uint32_t)16ULL)));
                if (t27) {
                    uint8_t t28 = gm_l4;
                    uint8_t t29 = gm_f_is_hex_digit_9lads51(t28);
                    gm_l5 = t29;
                } else {
                    uint8_t t30 = gm_l4;
                    uint8_t t31 = gm_f_is_digit_2hoggnj(t30);
                    gm_l5 = t31;
                }
                uint8_t t32 = gm_l5;
                if (t32) {
                    gm_l12 = ((uint8_t)1);
                } else {
                    uint8_t t33 = gm_l4;
                    uint8_t t34 = ((t33 == ((uint8_t)95ULL)));
                    gm_l12 = t34;
                }
                uint8_t t35 = gm_l12;
                uint8_t t36 = (uint8_t)!t35;
                if (t36) {
                    goto gm_lb1;
                }
                void * t37 = gm_l0;
                void * t38 = gm_l0;
                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)t38) + 24));
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 160, 9);
                uint64_t t42 = r40;
                GM_ST(uint64_t, (((uint8_t *)t37) + 24), t42);
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t43 = gm_l0;
    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 8));
    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 8) + 8));
    uint64_t t46 = gm_l3;
    void * t47 = gm_l0;
    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)t47) + 24));
    uint64_t t49 = (uintptr_t)t46;
    uint64_t t50 = (uintptr_t)t48;
    if (t49 > t50 || t50 > (uintptr_t)t45) gm_trap_slice(t49, t50, t45, gm_srct4c97p4hek1p, 162, 13);
    uint64_t t51 = ((uintptr_t)t48) - (uintptr_t)t46;
    gm_b16_8 t52;
    GM_ST(void *, (uint8_t *)&t52, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t52 + 8, (uintptr_t)(t51));
    gm_l6 = t52;
    {
        {
            void * t53 = gm_l2;
            {
                {
                    uint8_t t54 = (uint8_t)((((uint8_t *)t53))[16] != 0);
                    if (t54) {
                        goto gm_lb7;
                    }
                    gm_l13 = ((uint8_t)1);
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    gm_l13 = ((uint8_t)0);
                    goto gm_lb6;
                }
gm_lb8:;
                gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 163, 8);
            }
gm_lb6:;
            uint8_t t55 = gm_l13;
            if (!t55) {
                goto gm_lb5;
            }
            gm_b16_8 t56 = gm_l6;
            gm_b16_8 t57;
            GM_ST(void *, (uint8_t *)&t57, (void *)(gm_sfdbfrv46lihd));
            GM_ST(uintptr_t, (uint8_t *)&t57 + 8, (uintptr_t)(1));
            uint8_t t58 = gm_f_starts_with_6vvt01e(t56, t57);
            if (t58) {
                gm_l15 = ((uint8_t)1);
            } else {
                gm_b16_8 t59 = gm_l6;
                gm_b16_8 t60;
                GM_ST(void *, (uint8_t *)&t60, (void *)(gm_sfdbfrv46lihd));
                GM_ST(uintptr_t, (uint8_t *)&t60 + 8, (uintptr_t)(1));
                uint8_t t61 = gm_f_ends_with_biriu5l(t59, t60);
                gm_l15 = t61;
            }
            uint8_t t62 = gm_l15;
            if (t62) {
                gm_l14 = ((uint8_t)1);
            } else {
                gm_b16_8 t63 = gm_l6;
                gm_b16_8 t64;
                GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sebojpbfjfgaf));
                GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(2));
                uint8_t t65 = gm_f_contains_gkki4kq(t63, t64);
                gm_l14 = t65;
            }
            uint8_t t66 = gm_l14;
            if (!t66) {
                goto gm_lb5;
            }
            void * t67 = gm_l2;
            gm_b16_8 t68;
            GM_ST(void *, (uint8_t *)&t68, (void *)(gm_sg550i4fp569j));
            GM_ST(uintptr_t, (uint8_t *)&t68 + 8, (uintptr_t)(54));
            gm_th2lqbo77pvsc t69;
            GM_ST(uint8_t, (uint8_t *)&t69 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t69 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t69 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t69), t68);
            ((uint8_t *)&t69)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t67), t69);
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t70 = gm_l2;
    {
        {
            uint8_t t71 = (uint8_t)((((uint8_t *)t70))[16] != 0);
            if (t71) {
                goto gm_lb10;
            }
            gm_l16 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb10:;
        {
            gm_l16 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 166, 8);
    }
gm_lb9:;
    uint8_t t72 = gm_l16;
    if (t72) {
        gm_b16_8 t73 = gm_l6;
        gm_l7 = t73;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t74 = gm_l8;
                uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t76 = (t74 < t75);
                if (!t76) {
                    goto gm_lb12;
                }
                {
                    uint64_t t77 = gm_l8;
                    void * t78 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t80 = gm_l8;
                    uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t78) + (uintptr_t)t80 * 1));
                    gm_tf5srh4mp4b3i t82;
                    GM_ST(uint8_t, (uint8_t *)&t82 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t82 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t82 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t82 + 0), t77);
                    GM_ST(uint8_t, ((uint8_t *)&t82 + 8), t81);
                    gm_l17 = t82;
                    {
                        {
                            uint64_t t83 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
                            gm_l9 = t83;
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l17) + 8));
                            gm_l10 = t84;
                            {
                                {
                                    uint8_t t85 = gm_l10;
                                    uint8_t t86 = (!(t85 == ((uint8_t)95ULL)));
                                    if (!t86) {
                                        goto gm_lb18;
                                    }
                                    uint8_t t87 = gm_l10;
                                    uint32_t t88 = gm_f_digit_value_8ogbrqp(t87);
                                    uint32_t t89 = gm_l1;
                                    uint8_t t90 = (t88 >= t89);
                                    if (!t90) {
                                        goto gm_lb18;
                                    }
                                    {
                                        void * t91 = gm_l2;
                                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                        uint64_t t94 = gm_l9;
                                        uint64_t t95 = gm_l9;
                                        uint64_t r96; bool o97 = __builtin_add_overflow(t95, ((uint64_t)1ULL), &r96);
                                        if (o97) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 169, 79);
                                        uint64_t t98 = r96;
                                        uint64_t t99 = (uintptr_t)t94;
                                        uint64_t t100 = (uintptr_t)t98;
                                        if (t99 > t100 || t100 > (uintptr_t)t93) gm_trap_slice(t99, t100, t93, gm_srct4c97p4hek1p, 169, 71);
                                        uint64_t t101 = ((uintptr_t)t98) - (uintptr_t)t94;
                                        gm_b16_8 t102;
                                        GM_ST(void *, (uint8_t *)&t102, (void *)(((uint8_t *)t92 + (uintptr_t)t94 * 1)));
                                        GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(t101));
                                        uint32_t t103 = gm_l1;
                                        gm_b16_8 t104 = gm_f_radix_name_5kts8t0(t103);
                                        gm_t6j6smj7qoctu t105;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 0), t102);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t105 + 16), t104);
                                        gm_b16_8 t106 = gm_f_format_51h4888_sso7d0d((void *)NULL, cx, NULL, &t105);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t107 = GM_LD(gm_b16_8, ((uint8_t *)&t106));
                                        gm_th2lqbo77pvsc t108;
                                        GM_ST(uint8_t, (uint8_t *)&t108 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t108 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t108 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t108), t107);
                                        ((uint8_t *)&t108)[16] = 1;
                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t91), t108);
                                    }
                                    goto gm_lb12;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 167, 9);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t109 = gm_l8;
                uint64_t t110 = (uint64_t)((uint64_t)t109 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t110;
            }
        }
gm_lb12:;
    }
    uint64_t t111 = gm_l3;
    void * t112 = gm_l0;
    uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)t112) + 24));
    gm_t2lqu8jsj511d t114;
    GM_ST(uint64_t, ((uint8_t *)&t114 + 0), t111);
    GM_ST(uint64_t, ((uint8_t *)&t114 + 8), t113);
    F.ret = t114;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_scan_exponent_20o8k8o F;
    void * gm_l0; /* lx */
    void * gm_l1; /* err */
    uint8_t gm_l2; /* negative */
    gm_t2lqu8jsj511d gm_l3; /* digits */
    int64_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    GM_STACK_CHECK(&F, 559u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    int64_t gm_l9;
    void * t10 = gm_l0;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 189, 5);
    uint64_t t15 = r13;
    GM_ST(uint64_t, (((uint8_t *)t10) + 24), t15);
    gm_l2 = ((uint8_t)0);
    void * t16 = gm_l0;
    gm_tqs5p4n2tq19v t17 = gm_f_peek_72bostn(t16);
    gm_tqs5p4n2tq19v t18;
    GM_ST(uint8_t, ((uint8_t *)&t18), ((uint8_t)45ULL));
    ((uint8_t *)&t18)[1] = 1;
    uint8_t t19 = (gm_eqb44cb3cf1n(((uint8_t *)&t17), ((uint8_t *)&t18)));
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 24));
        uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
        if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 192, 9);
        uint64_t t25 = r23;
        GM_ST(uint64_t, (((uint8_t *)t20) + 24), t25);
        gm_l2 = ((uint8_t)1);
    } else {
        void * t26 = gm_l0;
        gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
        gm_tqs5p4n2tq19v t28;
        GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)43ULL));
        ((uint8_t *)&t28)[1] = 1;
        uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
        if (t29) {
            void * t30 = gm_l0;
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
            uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
            if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 195, 9);
            uint64_t t35 = r33;
            GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
        }
    }
    void * t36 = gm_l0;
    void * t37 = gm_l1;
    gm_t2lqu8jsj511d t38 = gm_f_scan_digits_jhpsv6j((void *)NULL, cx, NULL, t36, ((uint32_t)10ULL), t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t38;
    gm_l4 = ((int64_t)0LL);
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t44 = (uintptr_t)t42;
    uint64_t t45 = (uintptr_t)t43;
    if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_srct4c97p4hek1p, 199, 14);
    uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
    gm_l5 = t47;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t48 = gm_l6;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t50 = (t48 < t49);
            if (!t50) {
                goto gm_lb1;
            }
            {
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t53 = gm_l6;
                {
                    {
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t51) + (uintptr_t)t53 * 1));
                        gm_l7 = t54;
                        uint8_t t55 = gm_l7;
                        uint8_t t56 = (!(t55 == ((uint8_t)95ULL)));
                        if (t56) {
                            int64_t t57 = gm_l4;
                            int64_t r58; bool o59 = __builtin_mul_overflow(t57, ((int64_t)10LL), &r58);
                            int64_t t60 = o59 ? (((t57 < 0) == (((int64_t)10LL) < 0)) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r58;
                            uint8_t t61 = gm_l7;
                            uint8_t x64 = t61;
                            uint8_t r62 = (uint8_t)(x64 - ((uint8_t)48ULL)); bool o63 = r62 > x64;
                            if (o63) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 201, 41);
                            uint8_t t65 = r62;
                            int64_t t66 = (int64_t)t65;
                            int64_t r67; bool o68 = __builtin_add_overflow(t60, t66, &r67);
                            int64_t t69 = o68 ? ((t66 > 0) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r67;
                            int64_t r70; bool o71 = __builtin_add_overflow(((int64_t)100000LL), ((int64_t)1LL), &r70);
                            if (o71) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 201, 55);
                            int64_t t72 = r70;
                            int64_t t73 = (t69 < t72 ? t69 : t72);
                            gm_l4 = t73;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t74 = gm_l6;
            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t75;
        }
    }
gm_lb1:;
    int64_t t76 = gm_l4;
    uint8_t t77 = (t76 > ((int64_t)100000LL));
    if (t77) {
        void * t78 = gm_l1;
        {
            {
                uint8_t t79 = (uint8_t)((((uint8_t *)t78))[16] != 0);
                if (t79) {
                    goto gm_lb7;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb7:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb6;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 205, 12);
        }
gm_lb6:;
        uint8_t t80 = gm_l8;
        if (t80) {
            void * t81 = gm_l1;
            gm_tm98ap4112hee t82;
            GM_ST(int64_t, ((uint8_t *)&t82 + 0), ((int64_t)100000LL));
            gm_b16_8 t83 = gm_f_format_ufd866t((void *)NULL, cx, NULL, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
            gm_th2lqbo77pvsc t85;
            GM_ST(uint8_t, (uint8_t *)&t85 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t85 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t85 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t85), t84);
            ((uint8_t *)&t85)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t81), t85);
        }
        gm_l4 = ((int64_t)0LL);
    }
    uint8_t t86 = gm_l2;
    if (t86) {
        int64_t t87 = gm_l4;
        if (t87 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 210, 20);
        int64_t t88 = (int64_t)((uint64_t)0 - (uint64_t)t87);
        gm_l9 = t88;
    } else {
        int64_t t89 = gm_l4;
        gm_l9 = t89;
    }
    int64_t t90 = gm_l9;
    F.ret = t90;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_scan_exponent_20o8k8o F;
    void * gm_l0; /* lx */
    void * gm_l1; /* err */
    uint8_t gm_l2; /* negative */
    gm_t2lqu8jsj511d gm_l3; /* digits */
    int64_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    GM_STACK_CHECK(&F, 559u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    int64_t gm_l9;
    void * t10 = gm_l0;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 189, 5);
    uint64_t t15 = r13;
    GM_ST(uint64_t, (((uint8_t *)t10) + 24), t15);
    gm_l2 = ((uint8_t)0);
    void * t16 = gm_l0;
    gm_tqs5p4n2tq19v t17 = gm_f_peek_72bostn(t16);
    gm_tqs5p4n2tq19v t18;
    GM_ST(uint8_t, ((uint8_t *)&t18), ((uint8_t)45ULL));
    ((uint8_t *)&t18)[1] = 1;
    uint8_t t19 = (gm_eqb44cb3cf1n(((uint8_t *)&t17), ((uint8_t *)&t18)));
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 24));
        uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
        if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 192, 9);
        uint64_t t25 = r23;
        GM_ST(uint64_t, (((uint8_t *)t20) + 24), t25);
        gm_l2 = ((uint8_t)1);
    } else {
        void * t26 = gm_l0;
        gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
        gm_tqs5p4n2tq19v t28;
        GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)43ULL));
        ((uint8_t *)&t28)[1] = 1;
        uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
        if (t29) {
            void * t30 = gm_l0;
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
            uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
            if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 195, 9);
            uint64_t t35 = r33;
            GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
        }
    }
    void * t36 = gm_l0;
    void * t37 = gm_l1;
    gm_t2lqu8jsj511d t38 = gm_f_scan_digits_jhpsv6j_s3ehn79((void *)NULL, cx, NULL, t36, ((uint32_t)10ULL), t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t38;
    gm_l4 = ((int64_t)0LL);
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t44 = (uintptr_t)t42;
    uint64_t t45 = (uintptr_t)t43;
    if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_srct4c97p4hek1p, 199, 14);
    uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
    gm_l5 = t47;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t48 = gm_l6;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t50 = (t48 < t49);
            if (!t50) {
                goto gm_lb1;
            }
            {
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t53 = gm_l6;
                {
                    {
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t51) + (uintptr_t)t53 * 1));
                        gm_l7 = t54;
                        uint8_t t55 = gm_l7;
                        uint8_t t56 = (!(t55 == ((uint8_t)95ULL)));
                        if (t56) {
                            int64_t t57 = gm_l4;
                            int64_t r58; bool o59 = __builtin_mul_overflow(t57, ((int64_t)10LL), &r58);
                            int64_t t60 = o59 ? (((t57 < 0) == (((int64_t)10LL) < 0)) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r58;
                            uint8_t t61 = gm_l7;
                            uint8_t x64 = t61;
                            uint8_t r62 = (uint8_t)(x64 - ((uint8_t)48ULL)); bool o63 = r62 > x64;
                            if (o63) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 201, 41);
                            uint8_t t65 = r62;
                            int64_t t66 = (int64_t)t65;
                            int64_t r67; bool o68 = __builtin_add_overflow(t60, t66, &r67);
                            int64_t t69 = o68 ? ((t66 > 0) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r67;
                            int64_t r70; bool o71 = __builtin_add_overflow(((int64_t)100000LL), ((int64_t)1LL), &r70);
                            if (o71) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 201, 55);
                            int64_t t72 = r70;
                            int64_t t73 = (t69 < t72 ? t69 : t72);
                            gm_l4 = t73;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t74 = gm_l6;
            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t75;
        }
    }
gm_lb1:;
    int64_t t76 = gm_l4;
    uint8_t t77 = (t76 > ((int64_t)100000LL));
    if (t77) {
        void * t78 = gm_l1;
        {
            {
                uint8_t t79 = (uint8_t)((((uint8_t *)t78))[16] != 0);
                if (t79) {
                    goto gm_lb7;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb7:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb6;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 205, 12);
        }
gm_lb6:;
        uint8_t t80 = gm_l8;
        if (t80) {
            void * t81 = gm_l1;
            gm_tm98ap4112hee t82;
            GM_ST(int64_t, ((uint8_t *)&t82 + 0), ((int64_t)100000LL));
            gm_b16_8 t83 = gm_f_format_ufd866t_s3ehn79((void *)NULL, cx, NULL, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
            gm_th2lqbo77pvsc t85;
            GM_ST(uint8_t, (uint8_t *)&t85 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t85 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t85 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t85), t84);
            ((uint8_t *)&t85)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t81), t85);
        }
        gm_l4 = ((int64_t)0LL);
    }
    uint8_t t86 = gm_l2;
    if (t86) {
        int64_t t87 = gm_l4;
        if (t87 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 210, 20);
        int64_t t88 = (int64_t)((uint64_t)0 - (uint64_t)t87);
        gm_l9 = t88;
    } else {
        int64_t t89 = gm_l4;
        gm_l9 = t89;
    }
    int64_t t90 = gm_l9;
    F.ret = t90;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_scan_exponent_20o8k8o F;
    void * gm_l0; /* lx */
    void * gm_l1; /* err */
    uint8_t gm_l2; /* negative */
    gm_t2lqu8jsj511d gm_l3; /* digits */
    int64_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    GM_STACK_CHECK(&F, 559u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    int64_t gm_l9;
    void * t10 = gm_l0;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 189, 5);
    uint64_t t15 = r13;
    GM_ST(uint64_t, (((uint8_t *)t10) + 24), t15);
    gm_l2 = ((uint8_t)0);
    void * t16 = gm_l0;
    gm_tqs5p4n2tq19v t17 = gm_f_peek_72bostn(t16);
    gm_tqs5p4n2tq19v t18;
    GM_ST(uint8_t, ((uint8_t *)&t18), ((uint8_t)45ULL));
    ((uint8_t *)&t18)[1] = 1;
    uint8_t t19 = (gm_eqb44cb3cf1n(((uint8_t *)&t17), ((uint8_t *)&t18)));
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 24));
        uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
        if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 192, 9);
        uint64_t t25 = r23;
        GM_ST(uint64_t, (((uint8_t *)t20) + 24), t25);
        gm_l2 = ((uint8_t)1);
    } else {
        void * t26 = gm_l0;
        gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
        gm_tqs5p4n2tq19v t28;
        GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)43ULL));
        ((uint8_t *)&t28)[1] = 1;
        uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
        if (t29) {
            void * t30 = gm_l0;
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
            uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
            if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 195, 9);
            uint64_t t35 = r33;
            GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
        }
    }
    void * t36 = gm_l0;
    void * t37 = gm_l1;
    gm_t2lqu8jsj511d t38 = gm_f_scan_digits_jhpsv6j_s8bq5vr((void *)NULL, cx, NULL, t36, ((uint32_t)10ULL), t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t38;
    gm_l4 = ((int64_t)0LL);
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t44 = (uintptr_t)t42;
    uint64_t t45 = (uintptr_t)t43;
    if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_srct4c97p4hek1p, 199, 14);
    uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
    gm_l5 = t47;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t48 = gm_l6;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t50 = (t48 < t49);
            if (!t50) {
                goto gm_lb1;
            }
            {
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t53 = gm_l6;
                {
                    {
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t51) + (uintptr_t)t53 * 1));
                        gm_l7 = t54;
                        uint8_t t55 = gm_l7;
                        uint8_t t56 = (!(t55 == ((uint8_t)95ULL)));
                        if (t56) {
                            int64_t t57 = gm_l4;
                            int64_t r58; bool o59 = __builtin_mul_overflow(t57, ((int64_t)10LL), &r58);
                            int64_t t60 = o59 ? (((t57 < 0) == (((int64_t)10LL) < 0)) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r58;
                            uint8_t t61 = gm_l7;
                            uint8_t x64 = t61;
                            uint8_t r62 = (uint8_t)(x64 - ((uint8_t)48ULL)); bool o63 = r62 > x64;
                            if (o63) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 201, 41);
                            uint8_t t65 = r62;
                            int64_t t66 = (int64_t)t65;
                            int64_t r67; bool o68 = __builtin_add_overflow(t60, t66, &r67);
                            int64_t t69 = o68 ? ((t66 > 0) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r67;
                            int64_t r70; bool o71 = __builtin_add_overflow(((int64_t)100000LL), ((int64_t)1LL), &r70);
                            if (o71) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 201, 55);
                            int64_t t72 = r70;
                            int64_t t73 = (t69 < t72 ? t69 : t72);
                            gm_l4 = t73;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t74 = gm_l6;
            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t75;
        }
    }
gm_lb1:;
    int64_t t76 = gm_l4;
    uint8_t t77 = (t76 > ((int64_t)100000LL));
    if (t77) {
        void * t78 = gm_l1;
        {
            {
                uint8_t t79 = (uint8_t)((((uint8_t *)t78))[16] != 0);
                if (t79) {
                    goto gm_lb7;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb7:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb6;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 205, 12);
        }
gm_lb6:;
        uint8_t t80 = gm_l8;
        if (t80) {
            void * t81 = gm_l1;
            gm_tm98ap4112hee t82;
            GM_ST(int64_t, ((uint8_t *)&t82 + 0), ((int64_t)100000LL));
            gm_b16_8 t83 = gm_f_format_ufd866t_s8bq5vr((void *)NULL, cx, NULL, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
            gm_th2lqbo77pvsc t85;
            GM_ST(uint8_t, (uint8_t *)&t85 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t85 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t85 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t85), t84);
            ((uint8_t *)&t85)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t81), t85);
        }
        gm_l4 = ((int64_t)0LL);
    }
    uint8_t t86 = gm_l2;
    if (t86) {
        int64_t t87 = gm_l4;
        if (t87 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 210, 20);
        int64_t t88 = (int64_t)((uint64_t)0 - (uint64_t)t87);
        gm_l9 = t88;
    } else {
        int64_t t89 = gm_l4;
        gm_l9 = t89;
    }
    int64_t t90 = gm_l9;
    F.ret = t90;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) int64_t gm_f_scan_exponent_20o8k8o_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_scan_exponent_20o8k8o F;
    void * gm_l0; /* lx */
    void * gm_l1; /* err */
    uint8_t gm_l2; /* negative */
    gm_t2lqu8jsj511d gm_l3; /* digits */
    int64_t gm_l4; /* value */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint8_t gm_l7; /* c */
    GM_STACK_CHECK(&F, 559u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    int64_t gm_l9;
    void * t10 = gm_l0;
    void * t11 = gm_l0;
    uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)t11) + 24));
    uint64_t r13; bool o14 = __builtin_add_overflow(t12, ((uint64_t)1ULL), &r13);
    if (o14) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 189, 5);
    uint64_t t15 = r13;
    GM_ST(uint64_t, (((uint8_t *)t10) + 24), t15);
    gm_l2 = ((uint8_t)0);
    void * t16 = gm_l0;
    gm_tqs5p4n2tq19v t17 = gm_f_peek_72bostn(t16);
    gm_tqs5p4n2tq19v t18;
    GM_ST(uint8_t, ((uint8_t *)&t18), ((uint8_t)45ULL));
    ((uint8_t *)&t18)[1] = 1;
    uint8_t t19 = (gm_eqb44cb3cf1n(((uint8_t *)&t17), ((uint8_t *)&t18)));
    if (t19) {
        void * t20 = gm_l0;
        void * t21 = gm_l0;
        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)t21) + 24));
        uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)1ULL), &r23);
        if (o24) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 192, 9);
        uint64_t t25 = r23;
        GM_ST(uint64_t, (((uint8_t *)t20) + 24), t25);
        gm_l2 = ((uint8_t)1);
    } else {
        void * t26 = gm_l0;
        gm_tqs5p4n2tq19v t27 = gm_f_peek_72bostn(t26);
        gm_tqs5p4n2tq19v t28;
        GM_ST(uint8_t, ((uint8_t *)&t28), ((uint8_t)43ULL));
        ((uint8_t *)&t28)[1] = 1;
        uint8_t t29 = (gm_eqb44cb3cf1n(((uint8_t *)&t27), ((uint8_t *)&t28)));
        if (t29) {
            void * t30 = gm_l0;
            void * t31 = gm_l0;
            uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 24));
            uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
            if (o34) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 195, 9);
            uint64_t t35 = r33;
            GM_ST(uint64_t, (((uint8_t *)t30) + 24), t35);
        }
    }
    void * t36 = gm_l0;
    void * t37 = gm_l1;
    gm_t2lqu8jsj511d t38 = gm_f_scan_digits_jhpsv6j_sso7d0d((void *)NULL, cx, NULL, t36, ((uint32_t)10ULL), t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t38;
    gm_l4 = ((int64_t)0LL);
    void * t39 = gm_l0;
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
    uint64_t t42 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t44 = (uintptr_t)t42;
    uint64_t t45 = (uintptr_t)t43;
    if (t44 > t45 || t45 > (uintptr_t)t41) gm_trap_slice(t44, t45, t41, gm_srct4c97p4hek1p, 199, 14);
    uint64_t t46 = ((uintptr_t)t43) - (uintptr_t)t42;
    gm_b16_8 t47;
    GM_ST(void *, (uint8_t *)&t47, (void *)(((uint8_t *)t40 + (uintptr_t)t42 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t47 + 8, (uintptr_t)(t46));
    gm_l5 = t47;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t48 = gm_l6;
            uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t50 = (t48 < t49);
            if (!t50) {
                goto gm_lb1;
            }
            {
                void * t51 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t53 = gm_l6;
                {
                    {
                        uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)t51) + (uintptr_t)t53 * 1));
                        gm_l7 = t54;
                        uint8_t t55 = gm_l7;
                        uint8_t t56 = (!(t55 == ((uint8_t)95ULL)));
                        if (t56) {
                            int64_t t57 = gm_l4;
                            int64_t r58; bool o59 = __builtin_mul_overflow(t57, ((int64_t)10LL), &r58);
                            int64_t t60 = o59 ? (((t57 < 0) == (((int64_t)10LL) < 0)) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r58;
                            uint8_t t61 = gm_l7;
                            uint8_t x64 = t61;
                            uint8_t r62 = (uint8_t)(x64 - ((uint8_t)48ULL)); bool o63 = r62 > x64;
                            if (o63) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 201, 41);
                            uint8_t t65 = r62;
                            int64_t t66 = (int64_t)t65;
                            int64_t r67; bool o68 = __builtin_add_overflow(t60, t66, &r67);
                            int64_t t69 = o68 ? ((t66 > 0) ? ((int64_t)9223372036854775807LL) : ((int64_t)(-9223372036854775807LL - 1))) : r67;
                            int64_t r70; bool o71 = __builtin_add_overflow(((int64_t)100000LL), ((int64_t)1LL), &r70);
                            if (o71) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 201, 55);
                            int64_t t72 = r70;
                            int64_t t73 = (t69 < t72 ? t69 : t72);
                            gm_l4 = t73;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 199, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t74 = gm_l6;
            uint64_t t75 = (uint64_t)((uint64_t)t74 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t75;
        }
    }
gm_lb1:;
    int64_t t76 = gm_l4;
    uint8_t t77 = (t76 > ((int64_t)100000LL));
    if (t77) {
        void * t78 = gm_l1;
        {
            {
                uint8_t t79 = (uint8_t)((((uint8_t *)t78))[16] != 0);
                if (t79) {
                    goto gm_lb7;
                }
                gm_l8 = ((uint8_t)1);
                goto gm_lb6;
            }
gm_lb7:;
            {
                gm_l8 = ((uint8_t)0);
                goto gm_lb6;
            }
gm_lb8:;
            gm_trap("no match arm matched the scrutinee", gm_srct4c97p4hek1p, 205, 12);
        }
gm_lb6:;
        uint8_t t80 = gm_l8;
        if (t80) {
            void * t81 = gm_l1;
            gm_tm98ap4112hee t82;
            GM_ST(int64_t, ((uint8_t *)&t82 + 0), ((int64_t)100000LL));
            gm_b16_8 t83 = gm_f_format_ufd866t_sso7d0d((void *)NULL, cx, NULL, t82);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
            gm_th2lqbo77pvsc t85;
            GM_ST(uint8_t, (uint8_t *)&t85 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t85 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t85 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t85), t84);
            ((uint8_t *)&t85)[16] = 1;
            GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)t81), t85);
        }
        gm_l4 = ((int64_t)0LL);
    }
    uint8_t t86 = gm_l2;
    if (t86) {
        int64_t t87 = gm_l4;
        if (t87 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srct4c97p4hek1p, 210, 20);
        int64_t t88 = (int64_t)((uint64_t)0 - (uint64_t)t87);
        gm_l9 = t88;
    } else {
        int64_t t89 = gm_l4;
        gm_l9 = t89;
    }
    int64_t t90 = gm_l9;
    F.ret = t90;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_skip_to_closing_quote_qmb6ii3(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_skip_to_closing_quote_qmb6ii3 F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* i */
    uint8_t gm_l2; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 104u);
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
            uint64_t t8 = gm_l1;
            gm_tqs5p4n2tq19v t9 = gm_f_byte_b4v8vul(t7, t8);
            gm_l3 = t9;
            uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l3))[1] != 0);
            if (!t10) {
                goto gm_lb1;
            }
            uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            gm_l2 = t11;
            {
                uint8_t t12 = gm_l2;
                uint8_t t13 = ((t12 == ((uint8_t)39ULL)));
                if (t13) {
                    void * t14 = gm_l0;
                    uint64_t t15 = gm_l1;
                    uint64_t r16; bool o17 = __builtin_add_overflow(t15, ((uint64_t)1ULL), &r16);
                    if (o17) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 299, 22);
                    uint64_t t18 = r16;
                    GM_ST(uint64_t, (((uint8_t *)t14) + 24), t18);
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
                uint8_t t19 = gm_l2;
                gm_tqs5p4n2tq19v t20;
                GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)10ULL));
                GM_ST(uint8_t, ((uint8_t *)&t20 + 1), ((uint8_t)13ULL));
                uint8_t t21 = 0;
                if (gm_eqjmccqdb90f(((uint8_t *)&t20) + 0, ((uint8_t *)&t19))) t21 = 1;
                if (gm_eqjmccqdb90f(((uint8_t *)&t20) + 1, ((uint8_t *)&t19))) t21 = 1;
                uint8_t t22 = (uint8_t)(t21);
                if (t22) {
                    goto gm_lb1;
                }
                uint64_t t23 = gm_l1;
                uint64_t r24; bool o25 = __builtin_add_overflow(t23, ((uint64_t)1ULL), &r24);
                if (o25) gm_trap("integer overflow in `+`", gm_srct4c97p4hek1p, 303, 9);
                uint64_t t26 = r24;
                gm_l1 = t26;
            }
gm_lb3:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_unterminated_at_line_end_v8hbf1f F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 300u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        void * t4 = gm_l0;
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
        gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t2, t3, t5));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sjblck9bpb6r8));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(27));
        gm_t4gut2c9fj1kt t8;
        gm_f_error_s6hn871((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t8;
    }
    void * t9 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sae23ckujbpp9));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(106));
    gm_b0_1 t11 = gm_f_add_note_46v502s((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 32));
        gm_b0_1 t14 = gm_f_push_o4ckdr1((void *)NULL, cx, NULL, t13, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l2)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_unterminated_at_line_end_v8hbf1f F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 300u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        void * t4 = gm_l0;
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
        gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t2, t3, t5));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sjblck9bpb6r8));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(27));
        gm_t4gut2c9fj1kt t8;
        gm_f_error_s6hn871_s3ehn79((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t8;
    }
    void * t9 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sae23ckujbpp9));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(106));
    gm_b0_1 t11 = gm_f_add_note_46v502s_s3ehn79((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 32));
        gm_b0_1 t14 = gm_f_push_o4ckdr1_s3ehn79((void *)NULL, cx, NULL, t13, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l2)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_unterminated_at_line_end_v8hbf1f F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 300u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        void * t4 = gm_l0;
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
        gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t2, t3, t5));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sjblck9bpb6r8));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(27));
        gm_t4gut2c9fj1kt t8;
        gm_f_error_s6hn871_s8bq5vr((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t8;
    }
    void * t9 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sae23ckujbpp9));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(106));
    gm_b0_1 t11 = gm_f_add_note_46v502s_s8bq5vr((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 32));
        gm_b0_1 t14 = gm_f_push_o4ckdr1_s8bq5vr((void *)NULL, cx, NULL, t13, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l2)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_unterminated_at_line_end_v8hbf1f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_unterminated_at_line_end_v8hbf1f F;
    void * gm_l0; /* lx */
    uint64_t gm_l1; /* lo */
    GM_STACK_CHECK(&F, 300u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        uint64_t t3 = gm_l1;
        void * t4 = gm_l0;
        uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)t4) + 24));
        gm_tl874t2atnlh3 t6 = GM_CONV(gm_tl874t2atnlh3, gm_f_span_tg7cev6(t2, t3, t5));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sjblck9bpb6r8));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(27));
        gm_t4gut2c9fj1kt t8;
        gm_f_error_s6hn871_sso7d0d((void *)&t8, (void *)NULL, cx, NULL, t6, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t8;
    }
    void * t9 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t10;
    GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sae23ckujbpp9));
    GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(106));
    gm_b0_1 t11 = gm_f_add_note_46v502s_sso7d0d((void *)NULL, cx, NULL, t9, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 32));
        gm_b0_1 t14 = gm_f_push_o4ckdr1_sso7d0d((void *)NULL, cx, NULL, t13, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l2)));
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
